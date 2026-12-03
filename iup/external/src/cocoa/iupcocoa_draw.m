/** \file
 * \brief Cocoa Draw Functions
 *
 * See Copyright Notice in "iup.h"
 */

#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "iup.h"
#include "iup_attrib.h"
#include "iup_class.h"
#include "iup_object.h"
#include "iup_image.h"
#include "iup_drvdraw.h"
#include "iup_draw.h"

#include "iupcocoa_drv.h"
#include "iupcocoa_draw.h"

#ifdef GNUSTEP
/* Opal doesn't provide CGPathCreateWithRoundedRect; build it from four quarter-arcs. */
static CGPathRef CGPathCreateWithRoundedRect(CGRect rect, CGFloat cornerWidth, CGFloat cornerHeight, const CGAffineTransform* transform)
{
  (void)transform;
  CGMutablePathRef path = CGPathCreateMutable();
  CGFloat rx = cornerWidth;
  CGFloat ry = cornerHeight;
  CGFloat x = rect.origin.x, y = rect.origin.y;
  CGFloat w = rect.size.width, h = rect.size.height;

  if (rx > w * 0.5) rx = w * 0.5;
  if (ry > h * 0.5) ry = h * 0.5;

  CGPathMoveToPoint(path, NULL, x + rx, y);
  CGPathAddLineToPoint(path, NULL, x + w - rx, y);
  CGPathAddQuadCurveToPoint(path, NULL, x + w, y, x + w, y + ry);
  CGPathAddLineToPoint(path, NULL, x + w, y + h - ry);
  CGPathAddQuadCurveToPoint(path, NULL, x + w, y + h, x + w - rx, y + h);
  CGPathAddLineToPoint(path, NULL, x + rx, y + h);
  CGPathAddQuadCurveToPoint(path, NULL, x, y + h, x, y + h - ry);
  CGPathAddLineToPoint(path, NULL, x, y + ry);
  CGPathAddQuadCurveToPoint(path, NULL, x, y, x + rx, y);
  CGPathCloseSubpath(path);
  return path;
}
#endif

static CGColorRef iupCocoaDrawCreateColor(long color)
{
  unsigned char r = iupDrawRed(color);
  unsigned char g = iupDrawGreen(color);
  unsigned char b = iupDrawBlue(color);
  unsigned char a = iupDrawAlpha(color);

  CGFloat inv_byte = 1.0/255.0;
  CGFloat components[4];
  CGColorSpaceRef color_space = iupcocoaGetRGBColorSpace();
  CGColorRef the_color;

  components[0] = r*inv_byte;
  components[1] = g*inv_byte;
  components[2] = b*inv_byte;
  components[3] = a*inv_byte;

  the_color = CGColorCreate(color_space, components);
  CFAutorelease(the_color);
  return the_color;
}

static void iupCocoaAddEllipseInRect(CGContextRef ctx, CGRect rect)
{
#ifdef GNUSTEP
  /* Opal's CGContextAddEllipseInRect is a no-op stub. Approximate the ellipse with four cubic bezier curves. */
  CGFloat rx = rect.size.width  / 2.0;
  CGFloat ry = rect.size.height / 2.0;
  CGFloat cx = rect.origin.x + rx;
  CGFloat cy = rect.origin.y + ry;
  const CGFloat k = 0.5522847498307933;
  CGFloat kx = k * rx, ky = k * ry;

  CGContextMoveToPoint(ctx, cx + rx, cy);
  CGContextAddCurveToPoint(ctx, cx + rx, cy + ky, cx + kx, cy + ry, cx,       cy + ry);
  CGContextAddCurveToPoint(ctx, cx - kx, cy + ry, cx - rx, cy + ky, cx - rx,  cy);
  CGContextAddCurveToPoint(ctx, cx - rx, cy - ky, cx - kx, cy - ry, cx,       cy - ry);
  CGContextAddCurveToPoint(ctx, cx + kx, cy - ry, cx + rx, cy - ky, cx + rx,  cy);
  CGContextClosePath(ctx);
#else
  CGContextAddEllipseInRect(ctx, rect);
#endif
}

static void iupCocoaSetLineStyle(IdrawCanvas* dc, int style)
{
  CGContextRef cg_context = dc->cgContext;
  IupDrawStroke stroke;
  CGFloat dashes[IUP_DRAW_MAX_DASHES];
  int i;

  iupDrawGetStroke(dc->ih, style, &stroke);

  CGContextSetLineCap(cg_context, stroke.cap == IUP_DRAW_CAP_ROUND ? kCGLineCapRound :
                                  stroke.cap == IUP_DRAW_CAP_SQUARE ? kCGLineCapSquare : kCGLineCapButt);
  CGContextSetLineJoin(cg_context, stroke.join == IUP_DRAW_JOIN_ROUND ? kCGLineJoinRound :
                                   stroke.join == IUP_DRAW_JOIN_BEVEL ? kCGLineJoinBevel : kCGLineJoinMiter);
  CGContextSetMiterLimit(cg_context, (CGFloat)IUP_DRAW_MITER_LIMIT);

  if (stroke.dash_count == 0)
  {
    CGContextSetLineDash(cg_context, 0, NULL, 0);
    return;
  }

  for (i = 0; i < stroke.dash_count; i++)
    dashes[i] = (CGFloat)stroke.dashes[i];

  CGContextSetLineDash(cg_context, (CGFloat)stroke.dash_offset, dashes, stroke.dash_count);
}

#ifdef GNUSTEP
static int iupCocoaDrawConcatSwapsSkew(void)
{
  static int swaps = -1;
  if (swaps < 0)
  {
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(NULL, 1, 1, 8, 4, space, kCGImageAlphaPremultipliedLast);
    swaps = 0;
    if (ctx)
    {
      CGAffineTransform ctm;
      CGContextConcatCTM(ctx, CGAffineTransformMake(1, 1, 0, 1, 0, 0));
      ctm = CGContextGetCTM(ctx);
      swaps = fabs(ctm.c) > 0.5 && fabs(ctm.b) < 0.5;
      CGContextRelease(ctx);
    }
    CGColorSpaceRelease(space);
  }
  return swaps;
}
#endif

static void iupCocoaDrawApplyTransform(IdrawCanvas* dc, CGAffineTransform from, CGAffineTransform to)
{
  CGAffineTransform delta = CGAffineTransformConcat(to, CGAffineTransformInvert(from));
#ifdef GNUSTEP
  if (iupCocoaDrawConcatSwapsSkew())
  {
    CGFloat value = delta.b;
    delta.b = delta.c;
    delta.c = value;
  }
#endif
  CGContextConcatCTM(dc->cgContext, delta);
}

IUP_SDK_API IdrawCanvas* iupdrvDrawCreateCanvas(Ihandle* ih)
{
  IdrawCanvas* dc = calloc(1, sizeof(IdrawCanvas));
  dc->ih = ih;
  dc->release_context = 0;
  dc->draw_focus = 0;

  dc->cgContext = (CGContextRef)iupAttribGet(ih, "_IUP_PRINT_CONTEXT");
  if (dc->cgContext)
  {
    dc->w = iupAttribGetInt(ih, "_IUP_PRINT_WIDTH");
    dc->h = iupAttribGetInt(ih, "_IUP_PRINT_HEIGHT");
    CGContextSetLineCap(dc->cgContext, kCGLineCapButt);
    CGContextSetLineJoin(dc->cgContext, kCGLineJoinMiter);
    dc->user_transform = CGAffineTransformIdentity;
    dc->clip_transform = CGAffineTransformIdentity;
    iupAttribSet(ih, "DRAWDRIVER", "COCOA");
    return dc;
  }

  dc->canvasView = iupcocoaGetMainView(ih);

  CGRect bounds_rect = [dc->canvasView bounds];
  dc->w = bounds_rect.size.width;
  dc->h = bounds_rect.size.height;

  if (iupAttribGet(ih, "_IUP_GLCONTROLDATA"))
  {
    free(dc);
    return NULL;
  }

  if (dc->w <= 0 || dc->h <= 0)
  {
    free(dc);
    return NULL;
  }

  {
    NSBitmapImageRep* buffer = (NSBitmapImageRep*)iupAttribGet(ih, "_IUPCOCOA_CANVAS_BUFFER");
    NSWindow* window = [dc->canvasView window];
    CGFloat scale = window ? [window backingScaleFactor] : [[NSScreen mainScreen] backingScaleFactor];
    NSInteger pixels_w, pixels_h;

    if (scale < 1)
      scale = 1;
    pixels_w = (NSInteger)(dc->w * scale + 0.5);
    pixels_h = (NSInteger)(dc->h * scale + 0.5);

    if (buffer)
    {
      if ([buffer pixelsWide] != pixels_w || [buffer pixelsHigh] != pixels_h)
      {
        [buffer release];
        buffer = nil;
      }
    }

    if (!buffer)
    {
      NSBitmapImageRep* device_buffer = [[NSBitmapImageRep alloc]
        initWithBitmapDataPlanes:NULL
        pixelsWide:pixels_w
        pixelsHigh:pixels_h
        bitsPerSample:8
        samplesPerPixel:4
        hasAlpha:YES
        isPlanar:NO
        colorSpaceName:NSDeviceRGBColorSpace
        bytesPerRow:0
        bitsPerPixel:0];

      buffer = iupcocoaRetagBitmapRepSRGB(device_buffer);
      [buffer setSize:NSMakeSize(dc->w, dc->h)];

      iupAttribSet(ih, "_IUPCOCOA_CANVAS_BUFFER", (char*)buffer);
    }

    /* the bitmap context is flipped to match the flipped view */
    CGColorSpaceRef colorSpace = iupcocoaGetRGBColorSpace();

    CGBitmapInfo bitmapInfo = kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big;

    CGContextRef cgContext = CGBitmapContextCreate(
      [buffer bitmapData],
      [buffer pixelsWide],
      [buffer pixelsHigh],
      [buffer bitsPerSample],
      [buffer bytesPerRow],
      colorSpace,
      bitmapInfo
    );

    if (!cgContext)
    {
      free(dc);
      return NULL;
    }

    CGContextScaleCTM(cgContext, (CGFloat)pixels_w / dc->w, (CGFloat)pixels_h / dc->h);

    NSGraphicsContext* graphicsContext = [NSGraphicsContext graphicsContextWithCGContext:cgContext flipped:YES];

    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:graphicsContext];
    dc->cgContext = cgContext;
    dc->release_context = 1;
  }

  if (!dc->cgContext)
  {
    free(dc);
    iupcocoaLogError("Failed to get CGContextRef for drawing.");
    return NULL;
  }

  /* Apply Y-flip so IUP's top-down coordinate system maps correctly. */
  CGContextTranslateCTM(dc->cgContext, 0.0, dc->h);
  CGContextScaleCTM(dc->cgContext, 1.0, -1.0);

  CGContextSetLineCap(dc->cgContext, kCGLineCapButt);
  CGContextSetLineJoin(dc->cgContext, kCGLineJoinMiter);
  dc->user_transform = CGAffineTransformIdentity;
  dc->clip_transform = CGAffineTransformIdentity;

  dc->clip_state = 0;

  iupAttribSet(ih, "DRAWDRIVER", "COCOA");
  return dc;
}

IUP_SDK_API void iupdrvDrawSetTransform(IdrawCanvas* dc, const IupDrawMatrix* matrix)
{
  CGAffineTransform value = CGAffineTransformMake(matrix->a, matrix->b, matrix->c, matrix->d, matrix->e, matrix->f);
  iupCocoaDrawApplyTransform(dc, dc->user_transform, value);
  dc->user_transform = value;
}

IUP_SDK_API int iupdrvDrawBeginLayer(IdrawCanvas* dc, int alpha)
{
  IdrawLayer* layer = (IdrawLayer*)malloc(sizeof(IdrawLayer));
  if (!layer)
    return 0;

  layer->user_transform = dc->user_transform;
  layer->clip_transform = dc->clip_transform;
  layer->clip_x1 = dc->clip_x1;
  layer->clip_y1 = dc->clip_y1;
  layer->clip_x2 = dc->clip_x2;
  layer->clip_y2 = dc->clip_y2;
  layer->clip_state = dc->clip_state;
  layer->next = dc->layers;
  dc->layers = layer;

  dc->clip_state = 0;
  dc->clip_x1 = 0;
  dc->clip_y1 = 0;
  dc->clip_x2 = 0;
  dc->clip_y2 = 0;

  CGContextSaveGState(dc->cgContext);
  CGContextSetAlpha(dc->cgContext, alpha / 255.0);
  CGContextBeginTransparencyLayer(dc->cgContext, NULL);
  return 1;
}

IUP_SDK_API void iupdrvDrawEndLayer(IdrawCanvas* dc, int alpha)
{
  IdrawLayer* layer = dc->layers;
  (void)alpha;

  if (!layer)
    return;

  if (dc->clip_state == 1)
    CGContextRestoreGState(dc->cgContext);

  CGContextEndTransparencyLayer(dc->cgContext);
  CGContextRestoreGState(dc->cgContext);

  dc->user_transform = layer->user_transform;
  dc->clip_transform = layer->clip_transform;
  dc->clip_x1 = layer->clip_x1;
  dc->clip_y1 = layer->clip_y1;
  dc->clip_x2 = layer->clip_x2;
  dc->clip_y2 = layer->clip_y2;
  dc->clip_state = layer->clip_state;
  dc->layers = layer->next;
  free(layer);
}

IUP_SDK_API void iupdrvDrawKillCanvas(IdrawCanvas* dc)
{
  if (!dc) return;

  while (dc->layers)
    iupdrvDrawEndLayer(dc, 255);

  if (dc->release_context)
  {
    [NSGraphicsContext restoreGraphicsState];
    if (dc->cgContext)
    {
      CGContextRelease(dc->cgContext);
    }
  }

  free(dc);
}

IUP_SDK_API void iupdrvDrawFlush(IdrawCanvas* dc)
{
  if (dc->draw_focus)
  {
    CGRect cocoa_rect = CGRectMake(dc->focus_x1, dc->focus_y1,
                                   dc->focus_x2 - dc->focus_x1 + 1,
                                   dc->focus_y2 - dc->focus_y1 + 1);
    NSGraphicsContext* nsContext = [NSGraphicsContext graphicsContextWithCGContext:dc->cgContext flipped:YES];
    CGContextSaveGState(dc->cgContext);
    iupCocoaDrawApplyTransform(dc, dc->user_transform, dc->focus_transform);
    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:nsContext];
    NSSetFocusRingStyle(NSFocusRingOnly);
    [[NSBezierPath bezierPathWithRect:cocoa_rect] fill];
    [NSGraphicsContext restoreGraphicsState];
    CGContextRestoreGState(dc->cgContext);

    dc->draw_focus = 0;
  }

  CGContextFlush(dc->cgContext);

#ifdef GNUSTEP
  /* Opal's fast path is ARGB only; CGBitmapContextGetData forces the flush and colour convert into the user buffer */
  CGBitmapContextGetData(dc->cgContext);
#endif

  if (dc->canvasView && !iupAttribGet(dc->ih, "CGCONTEXT"))
  {
    iupAttribSet(dc->ih, "_IUPCOCOA_BUFFER_PENDING", "1");
    [dc->canvasView setNeedsDisplay:YES];
  }
}

IUP_SDK_API void iupdrvDrawGetSize(IdrawCanvas* dc, int* w, int* h)
{
  if (w) *w = iupROUND(dc->w);
  if (h) *h = iupROUND(dc->h);
}

IUP_SDK_API void iupdrvDrawRectangle(IdrawCanvas* dc, int x1, int y1, int x2, int y2, long color, int style, int line_width)
{
  CGContextRef cg_context = dc->cgContext;
  CGColorRef the_color = iupCocoaDrawCreateColor(color);

  iupDrawCheckSwapCoord(x1, x2);
  iupDrawCheckSwapCoord(y1, y2);

  CGRect iup_rect = CGRectMake(x1, y1, x2 - x1 + 1, y2 - y1 + 1);

  if (style == IUP_DRAW_FILL)
  {
    CGContextSetFillColorWithColor(cg_context, the_color);
    CGContextFillRect(cg_context, iup_rect);
  }
  else
  {
    CGContextSetStrokeColorWithColor(cg_context, the_color);
    CGContextSetLineWidth(cg_context, (CGFloat)line_width);
    iupCocoaSetLineStyle(dc, style);

    if (line_width == 1)
    {
      /* Use CGRectInset for pixel-perfect 1px lines */
      CGContextStrokeRect(cg_context, CGRectInset(iup_rect, 0.5, 0.5));
    }
    else
    {
      CGContextStrokeRect(cg_context, iup_rect);
    }
  }
}

IUP_SDK_API void iupdrvDrawLine(IdrawCanvas* dc, int x1, int y1, int x2, int y2, long color, int style, int line_width)
{
  CGContextRef cg_context = dc->cgContext;
  CGColorRef the_color = iupCocoaDrawCreateColor(color);

  CGContextSetStrokeColorWithColor(cg_context, the_color);
  CGContextSetLineWidth(cg_context, (CGFloat)line_width);
  iupCocoaSetLineStyle(dc, style);

  CGContextBeginPath(cg_context);

  if (line_width == 1)
  {
    if (x1 == x2)
    {
      iupDrawCheckSwapCoord(y1, y2);
      CGContextMoveToPoint(cg_context, x1 + 0.5, y1);
      CGContextAddLineToPoint(cg_context, x1 + 0.5, y2 + 1);
    }
    else if (y1 == y2)
    {
      iupDrawCheckSwapCoord(x1, x2);
      CGContextMoveToPoint(cg_context, x1, y1 + 0.5);
      CGContextAddLineToPoint(cg_context, x2 + 1, y1 + 0.5);
    }
    else
    {
      CGContextMoveToPoint(cg_context, x1, y1);
      CGContextAddLineToPoint(cg_context, x2, y2);
    }
  }
  else
  {
    CGContextMoveToPoint(cg_context, x1, y1);
    CGContextAddLineToPoint(cg_context, x2, y2);
  }

  CGContextStrokePath(cg_context);
}

IUP_SDK_API void iupdrvDrawArc(IdrawCanvas* dc, int x1, int y1, int x2, int y2, double a1, double a2, long color, int style, int line_width)
{
  CGContextRef cg_context = dc->cgContext;
  CGColorRef the_color = iupCocoaDrawCreateColor(color);

  iupDrawCheckSwapCoord(x1, x2);
  iupDrawCheckSwapCoord(y1, y2);

  CGFloat w = x2 - x1 + 1;
  CGFloat h = y2 - y1 + 1;
  if (w <= 0 || h <= 0) return;

  CGFloat xc = x1 + w/2.0;
  CGFloat yc = y1 + h/2.0;

  if (a2 < a1) a2 += 360.0;

  CGFloat rad1 = -a1 * M_PI / 180.0;
  CGFloat rad2 = -a2 * M_PI / 180.0;
  int is_clockwise = 1;

  if (w == h)
  {
    CGContextBeginPath(cg_context);

    if (style == IUP_DRAW_FILL)
    {
      CGContextSetFillColorWithColor(cg_context, the_color);
      CGContextMoveToPoint(cg_context, xc, yc);
      CGContextAddArc(cg_context, xc, yc, 0.5*w, rad1, rad2, is_clockwise);
      CGContextClosePath(cg_context);
      CGContextFillPath(cg_context);
    }
    else
    {
      CGContextSetStrokeColorWithColor(cg_context, the_color);
      CGContextSetLineWidth(cg_context, (CGFloat)line_width);
      iupCocoaSetLineStyle(dc, style);
      CGContextAddArc(cg_context, xc, yc, 0.5*w, rad1, rad2, is_clockwise);
      CGContextStrokePath(cg_context);
    }
  }
  else
  {
    if (style == IUP_DRAW_FILL)
    {
      CGContextSetFillColorWithColor(cg_context, the_color);

      CGContextSaveGState(cg_context);
      CGContextTranslateCTM(cg_context, xc, yc);
      CGContextScaleCTM(cg_context, w/2.0, h/2.0);

      CGContextBeginPath(cg_context);
      CGContextMoveToPoint(cg_context, 0, 0);
      CGContextAddArc(cg_context, 0, 0, 1.0, rad1, rad2, is_clockwise);
      CGContextClosePath(cg_context);
      CGContextFillPath(cg_context);

      CGContextRestoreGState(cg_context);
    }
    else
    {
      CGContextSetStrokeColorWithColor(cg_context, the_color);
      CGContextSetLineWidth(cg_context, (CGFloat)line_width);
      iupCocoaSetLineStyle(dc, style);

      CGMutablePathRef path = CGPathCreateMutable();
      CGAffineTransform transform = CGAffineTransformMakeTranslation(xc, yc);
      transform = CGAffineTransformScale(transform, w/2.0, h/2.0);

      CGPathAddArc(path, &transform, 0, 0, 1.0, rad1, rad2, is_clockwise);

      CGContextBeginPath(cg_context);
      CGContextAddPath(cg_context, path);
      CGPathRelease(path);

      CGContextStrokePath(cg_context);
    }
  }
}

IUP_SDK_API void iupdrvDrawEllipse(IdrawCanvas* dc, int x1, int y1, int x2, int y2, long color, int style, int line_width)
{
  CGContextRef cg_context = dc->cgContext;
  CGColorRef the_color = iupCocoaDrawCreateColor(color);

  iupDrawCheckSwapCoord(x1, x2);
  iupDrawCheckSwapCoord(y1, y2);

  CGFloat w = x2 - x1 + 1;
  CGFloat h = y2 - y1 + 1;
  if (w <= 0 || h <= 0) return;

  CGRect rect = CGRectMake((CGFloat)x1, (CGFloat)y1, w, h);

  CGContextBeginPath(cg_context);
  iupCocoaAddEllipseInRect(cg_context, rect);

  if (style == IUP_DRAW_FILL)
  {
    CGContextSetFillColorWithColor(cg_context, the_color);
    CGContextFillPath(cg_context);
  }
  else
  {
    CGContextSetStrokeColorWithColor(cg_context, the_color);
    CGContextSetLineWidth(cg_context, (CGFloat)line_width);
    iupCocoaSetLineStyle(dc, style);
    CGContextStrokePath(cg_context);
  }
}

IUP_SDK_API void iupdrvDrawPolygon(IdrawCanvas* dc, int* points, int count, long color, int style, int line_width)
{
  CGContextRef cg_context = dc->cgContext;
  CGColorRef the_color = iupCocoaDrawCreateColor(color);

  if (style == IUP_DRAW_FILL)
    CGContextSetFillColorWithColor(cg_context, the_color);
  else
  {
    CGContextSetStrokeColorWithColor(cg_context, the_color);
    CGContextSetLineWidth(cg_context, (CGFloat)line_width);
    iupCocoaSetLineStyle(dc, style);
  }

  CGContextBeginPath(cg_context);
  CGContextMoveToPoint(cg_context, (CGFloat)points[0], (CGFloat)points[1]);

  for (int i = 1; i < count; i++)
    CGContextAddLineToPoint(cg_context, (CGFloat)points[2*i], (CGFloat)points[2*i+1]);

  CGContextClosePath(cg_context);

  if (style == IUP_DRAW_FILL)
    CGContextFillPath(cg_context);
  else
    CGContextStrokePath(cg_context);
}

IUP_SDK_API void iupdrvDrawPixel(IdrawCanvas* dc, int x, int y, long color)
{
  CGContextRef cg_context = dc->cgContext;
  CGColorRef the_color = iupCocoaDrawCreateColor(color);

  CGContextSetFillColorWithColor(cg_context, the_color);
  CGContextFillRect(cg_context, CGRectMake((CGFloat)x, (CGFloat)y, 1.0, 1.0));
}

IUP_SDK_API void iupdrvDrawRoundedRectangle(IdrawCanvas* dc, int x1, int y1, int x2, int y2, int corner_radius, long color, int style, int line_width)
{
  CGContextRef cg_context = dc->cgContext;
  CGColorRef the_color = iupCocoaDrawCreateColor(color);
  CGFloat radius = (CGFloat)corner_radius;

  iupDrawCheckSwapCoord(x1, x2);
  iupDrawCheckSwapCoord(y1, y2);

  CGFloat max_radius = ((x2 - x1) < (y2 - y1)) ? (CGFloat)(x2 - x1) / 2.0f : (CGFloat)(y2 - y1) / 2.0f;
  if (radius > max_radius)
    radius = max_radius;

  if (style == IUP_DRAW_FILL)
    CGContextSetFillColorWithColor(cg_context, the_color);
  else
  {
    CGContextSetStrokeColorWithColor(cg_context, the_color);
    CGContextSetLineWidth(cg_context, (CGFloat)line_width);
    iupCocoaSetLineStyle(dc, style);
  }

  CGRect rect = CGRectMake((CGFloat)x1, (CGFloat)y1, (CGFloat)(x2 - x1 + 1), (CGFloat)(y2 - y1 + 1));
  CGPathRef path = CGPathCreateWithRoundedRect(rect, radius, radius, NULL);

  CGContextBeginPath(cg_context);
  CGContextAddPath(cg_context, path);

  if (style == IUP_DRAW_FILL)
    CGContextFillPath(cg_context);
  else
    CGContextStrokePath(cg_context);

  CGPathRelease(path);
}

IUP_SDK_API void iupdrvDrawBezier(IdrawCanvas* dc, int x1, int y1, int x2, int y2, int x3, int y3, int x4, int y4, long color, int style, int line_width)
{
  CGContextRef cg_context = dc->cgContext;
  CGColorRef the_color = iupCocoaDrawCreateColor(color);

  if (style == IUP_DRAW_FILL)
    CGContextSetFillColorWithColor(cg_context, the_color);
  else
  {
    CGContextSetStrokeColorWithColor(cg_context, the_color);
    CGContextSetLineWidth(cg_context, (CGFloat)line_width);
    iupCocoaSetLineStyle(dc, style);
  }

  CGContextBeginPath(cg_context);
  CGContextMoveToPoint(cg_context, (CGFloat)x1, (CGFloat)y1);
  CGContextAddCurveToPoint(cg_context,
                           (CGFloat)x2, (CGFloat)y2,
                           (CGFloat)x3, (CGFloat)y3,
                           (CGFloat)x4, (CGFloat)y4);

  if (style == IUP_DRAW_FILL)
    CGContextFillPath(cg_context);
  else
    CGContextStrokePath(cg_context);
}

IUP_SDK_API void iupdrvDrawQuadraticBezier(IdrawCanvas* dc, int x1, int y1, int x2, int y2, int x3, int y3, long color, int style, int line_width)
{
  int cx1, cy1, cx2, cy2;

  cx1 = x1 + ((2 * (x2 - x1)) / 3);
  cy1 = y1 + ((2 * (y2 - y1)) / 3);
  cx2 = x3 + ((2 * (x2 - x3)) / 3);
  cy2 = y3 + ((2 * (y2 - y3)) / 3);

  iupdrvDrawBezier(dc, x1, y1, cx1, cy1, cx2, cy2, x3, y3, color, style, line_width);
}

static void iupCocoaBuildPath(CGContextRef ctx, const IupPathSeg* segs, int count)
{
  int i;

  for (i = 0; i < count; i++)
  {
    switch (segs[i].op)
    {
    case IUP_PATHSEG_MOVE_TO:
      CGContextMoveToPoint(ctx, (CGFloat)segs[i].x1, (CGFloat)segs[i].y1);
      break;
    case IUP_PATHSEG_LINE_TO:
      CGContextAddLineToPoint(ctx, (CGFloat)segs[i].x1, (CGFloat)segs[i].y1);
      break;
    case IUP_PATHSEG_CURVE_TO:
      CGContextAddCurveToPoint(ctx, (CGFloat)segs[i].x1, (CGFloat)segs[i].y1, (CGFloat)segs[i].x2, (CGFloat)segs[i].y2, (CGFloat)segs[i].x3, (CGFloat)segs[i].y3);
      break;
    case IUP_PATHSEG_QUAD_TO:
      CGContextAddQuadCurveToPoint(ctx, (CGFloat)segs[i].x1, (CGFloat)segs[i].y1, (CGFloat)segs[i].x2, (CGFloat)segs[i].y2);
      break;
    case IUP_PATHSEG_ARC_TO:
    {
      double bez[24];
      int j, n = iupDrawPathArcToCurves(&segs[i], bez);
      for (j = 0; j < n; j++)
        CGContextAddCurveToPoint(ctx, (CGFloat)bez[j * 6], (CGFloat)bez[j * 6 + 1], (CGFloat)bez[j * 6 + 2], (CGFloat)bez[j * 6 + 3], (CGFloat)bez[j * 6 + 4], (CGFloat)bez[j * 6 + 5]);
      break;
    }
    case IUP_PATHSEG_CLOSE:
      CGContextClosePath(ctx);
      break;
    }
  }
}

static void iupCocoaClipPath(CGContextRef ctx, int rule)
{
  if (rule == IUP_PATH_RULE_EVENODD)
    CGContextEOClip(ctx);
  else
    CGContextClip(ctx);
}

static CGGradientRef iupCocoaCreateGradient(CGColorSpaceRef colorSpace, const IupDrawSource* src)
{
  CGFloat components[IUP_GRADIENT_MAX_STOPS * 4];
  CGFloat locations[IUP_GRADIENT_MAX_STOPS];
  int i;

  for (i = 0; i < src->count; i++)
  {
    components[i*4+0] = iupDrawRed(src->colors[i]) / 255.0f;
    components[i*4+1] = iupDrawGreen(src->colors[i]) / 255.0f;
    components[i*4+2] = iupDrawBlue(src->colors[i]) / 255.0f;
    components[i*4+3] = iupDrawAlpha(src->colors[i]) / 255.0f;
    locations[i] = src->offsets[i];
  }

  return CGGradientCreateWithColorComponents(colorSpace, components, locations, src->count);
}

static void iupCocoaDrawGradient(CGContextRef ctx, CGGradientRef gradient, const IupDrawSource* src)
{
  if (src->type == IUP_SOURCE_LINEAR_GRADIENT)
  {
    int gx1 = src->x1, gy1 = src->y1, gx2 = src->x2, gy2 = src->y2;

    iupDrawCheckSwapCoord(gx1, gx2);
    iupDrawCheckSwapCoord(gy1, gy2);

    CGFloat w = (CGFloat)(gx2 - gx1);
    CGFloat h = (CGFloat)(gy2 - gy1);
    CGFloat rad = -src->angle * M_PI / 180.0f;
    CGFloat cx = gx1 + w / 2.0f;
    CGFloat cy = gy1 + h / 2.0f;

    CGPoint start = CGPointMake(cx - (w * cos(rad)) / 2.0f, cy - (h * sin(rad)) / 2.0f);
    CGPoint end = CGPointMake(cx + (w * cos(rad)) / 2.0f, cy + (h * sin(rad)) / 2.0f);

    CGContextDrawLinearGradient(ctx, gradient, start, end, kCGGradientDrawsBeforeStartLocation | kCGGradientDrawsAfterEndLocation);
  }
  else
    CGContextDrawRadialGradient(ctx, gradient, CGPointMake((CGFloat)src->cx, (CGFloat)src->cy), 0, CGPointMake((CGFloat)src->cx, (CGFloat)src->cy), (CGFloat)src->radius, kCGGradientDrawsAfterEndLocation);
}

#ifdef GNUSTEP
static void iupCocoaDrawGradientPathGNUstep(IdrawCanvas* dc, const IupDrawSource* src, int rule, const IupPathSeg* segs, int count, int x1, int y1, int x2, int y2)
{
  int iw = x2 - x1 + 1;
  int ih = y2 - y1 + 1;

  if (iw <= 0 || ih <= 0)
    return;

  {
    CGColorSpaceRef colorSpace = iupcocoaGetRGBColorSpace();
    CGGradientRef gradient = iupCocoaCreateGradient(colorSpace, src);
    size_t bpr = 4 * iw;
    unsigned char* tmp = calloc((size_t)ih * bpr, 1);

    if (tmp)
    {
      CGContextRef tctx = CGBitmapContextCreate(tmp, iw, ih, 8, bpr, colorSpace, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
      if (tctx)
      {
        if (src->type == IUP_SOURCE_LINEAR_GRADIENT)
        {
          int gx1 = src->x1, gy1 = src->y1, gx2 = src->x2, gy2 = src->y2;
          iupDrawCheckSwapCoord(gx1, gx2);
          iupDrawCheckSwapCoord(gy1, gy2);

          CGFloat gw = (CGFloat)(gx2 - gx1);
          CGFloat gh = (CGFloat)(gy2 - gy1);
          CGFloat rad = -src->angle * M_PI / 180.0f;
          CGFloat gcx = gx1 + gw / 2.0f;
          CGFloat gcy = gy1 + gh / 2.0f;

          CGPoint start = CGPointMake(gcx - (gw * cos(rad)) / 2.0f - x1, gcy - (gh * sin(rad)) / 2.0f - y1);
          CGPoint end = CGPointMake(gcx + (gw * cos(rad)) / 2.0f - x1, gcy + (gh * sin(rad)) / 2.0f - y1);
          CGContextDrawLinearGradient(tctx, gradient, start, end, kCGGradientDrawsBeforeStartLocation | kCGGradientDrawsAfterEndLocation);
        }
        else
          CGContextDrawRadialGradient(tctx, gradient, CGPointMake((CGFloat)(src->cx - x1), (CGFloat)(src->cy - y1)), 0, CGPointMake((CGFloat)(src->cx - x1), (CGFloat)(src->cy - y1)), (CGFloat)src->radius, kCGGradientDrawsAfterEndLocation);

        CGImageRef img = CGBitmapContextCreateImage(tctx);
        if (img)
        {
          CGContextSaveGState(dc->cgContext);
          CGContextBeginPath(dc->cgContext);
          iupCocoaBuildPath(dc->cgContext, segs, count);
          iupCocoaClipPath(dc->cgContext, rule);
          CGContextTranslateCTM(dc->cgContext, (CGFloat)x1, (CGFloat)(y1 + ih));
          CGContextScaleCTM(dc->cgContext, 1.0, -1.0);
          CGContextDrawImage(dc->cgContext, CGRectMake(0, 0, iw, ih), img);
          CGContextRestoreGState(dc->cgContext);
          CGImageRelease(img);
        }
        CGContextRelease(tctx);
      }
      free(tmp);
    }

    CGGradientRelease(gradient);
  }
}
#endif

IUP_SDK_API void iupdrvDrawPathFill(IdrawCanvas* dc, const IupPathSeg* segs, int count, const IupDrawSource* src, int rule)
{
  CGContextRef ctx = dc->cgContext;

  CGContextBeginPath(ctx);
  iupCocoaBuildPath(ctx, segs, count);

  if (src->type == IUP_SOURCE_SOLID)
  {
    CGColorRef the_color = iupCocoaDrawCreateColor(src->color);
    CGContextSetFillColorWithColor(ctx, the_color);
    if (rule == IUP_PATH_RULE_EVENODD)
      CGContextEOFillPath(ctx);
    else
      CGContextFillPath(ctx);
    return;
  }

#ifdef GNUSTEP
  {
    int x1, y1, x2, y2;
    iupDrawPathGetBBox(segs, count, &x1, &y1, &x2, &y2);
    iupCocoaDrawGradientPathGNUstep(dc, src, rule, segs, count, x1, y1, x2, y2);
  }
#else
  CGContextSaveGState(ctx);
  iupCocoaClipPath(ctx, rule);
  {
    CGColorSpaceRef colorSpace = iupcocoaGetRGBColorSpace();
    CGGradientRef gradient = iupCocoaCreateGradient(colorSpace, src);
    iupCocoaDrawGradient(ctx, gradient, src);
    CGGradientRelease(gradient);
  }
  CGContextRestoreGState(ctx);
#endif
}

IUP_SDK_API void iupdrvDrawPathStroke(IdrawCanvas* dc, const IupPathSeg* segs, int count, const IupDrawSource* src, int style, int line_width)
{
  CGContextRef ctx = dc->cgContext;

  CGContextBeginPath(ctx);
  iupCocoaBuildPath(ctx, segs, count);

  if (src->type == IUP_SOURCE_SOLID)
  {
    CGColorRef the_color = iupCocoaDrawCreateColor(src->color);
    CGContextSetStrokeColorWithColor(ctx, the_color);
    CGContextSetLineWidth(ctx, (CGFloat)line_width);
    iupCocoaSetLineStyle(dc, style);
    CGContextStrokePath(ctx);
    return;
  }

#ifdef GNUSTEP
  {
    CGColorRef the_color = iupCocoaDrawCreateColor(src->colors[0]);
    CGContextSetStrokeColorWithColor(ctx, the_color);
    CGContextSetLineWidth(ctx, (CGFloat)line_width);
    iupCocoaSetLineStyle(dc, style);
    CGContextStrokePath(ctx);
  }
#else
  CGContextSetLineWidth(ctx, (CGFloat)line_width);
  iupCocoaSetLineStyle(dc, style);
  CGContextReplacePathWithStrokedPath(ctx);

  CGContextSaveGState(ctx);
  CGContextClip(ctx);
  {
    CGColorSpaceRef colorSpace = iupcocoaGetRGBColorSpace();
    CGGradientRef gradient = iupCocoaCreateGradient(colorSpace, src);
    iupCocoaDrawGradient(ctx, gradient, src);
    CGGradientRelease(gradient);
  }
  CGContextRestoreGState(ctx);
#endif
}

IUP_SDK_API void iupdrvDrawSetClipPath(IdrawCanvas* dc, const IupPathSeg* segs, int count, int rule)
{
  int x1, y1, x2, y2;

  iupdrvDrawResetClip(dc);

  CGContextSaveGState(dc->cgContext);
  dc->clip_state = 1;
  dc->clip_transform = dc->user_transform;

  CGContextBeginPath(dc->cgContext);
  iupCocoaBuildPath(dc->cgContext, segs, count);
  iupCocoaClipPath(dc->cgContext, rule);

  iupDrawPathGetBBox(segs, count, &x1, &y1, &x2, &y2);
  dc->clip_x1 = (CGFloat)x1;
  dc->clip_y1 = (CGFloat)y1;
  dc->clip_x2 = (CGFloat)x2;
  dc->clip_y2 = (CGFloat)y2;
}

IUP_SDK_API void iupdrvDrawGetClipRect(IdrawCanvas* dc, int* x1, int* y1, int* x2, int* y2)
{
  if (x1) *x1 = (int)dc->clip_x1;
  if (y1) *y1 = (int)dc->clip_y1;
  if (x2) *x2 = (int)dc->clip_x2;
  if (y2) *y2 = (int)dc->clip_y2;
}

IUP_SDK_API void iupdrvDrawSetClipRect(IdrawCanvas* dc, int x1, int y1, int x2, int y2)
{
  if (x1 == 0 && y1 == 0 && x2 == 0 && y2 == 0)
  {
    iupdrvDrawResetClip(dc);
    return;
  }

  iupDrawCheckSwapCoord(x1, x2);
  iupDrawCheckSwapCoord(y1, y2);

  iupdrvDrawResetClip(dc);

  CGContextSaveGState(dc->cgContext);
  dc->clip_state = 1;
  dc->clip_transform = dc->user_transform;

  CGRect clip_rect = CGRectMake(x1, y1, x2 - x1 + 1, y2 - y1 + 1);
  CGContextClipToRect(dc->cgContext, clip_rect);

  dc->clip_x1 = (CGFloat)x1;
  dc->clip_y1 = (CGFloat)y1;
  dc->clip_x2 = (CGFloat)x2;
  dc->clip_y2 = (CGFloat)y2;
}

IUP_SDK_API void iupdrvDrawSetClipRoundedRect(IdrawCanvas* dc, int x1, int y1, int x2, int y2, int corner_radius)
{
  CGFloat radius = (CGFloat)corner_radius;

  if (x1 == 0 && y1 == 0 && x2 == 0 && y2 == 0)
  {
    iupdrvDrawResetClip(dc);
    return;
  }

  iupDrawCheckSwapCoord(x1, x2);
  iupDrawCheckSwapCoord(y1, y2);

  CGFloat w = (CGFloat)(x2 - x1 + 1);
  CGFloat h = (CGFloat)(y2 - y1 + 1);

  CGFloat max_radius = (w < h) ? w / 2.0f : h / 2.0f;
  if (radius > max_radius)
    radius = max_radius;

  iupdrvDrawResetClip(dc);

  CGContextSaveGState(dc->cgContext);
  dc->clip_state = 1;
  dc->clip_transform = dc->user_transform;

  CGRect rect = CGRectMake((CGFloat)x1, (CGFloat)y1, w, h);
  CGPathRef path = CGPathCreateWithRoundedRect(rect, radius, radius, NULL);

  CGContextBeginPath(dc->cgContext);
  CGContextAddPath(dc->cgContext, path);
  CGContextClip(dc->cgContext);

  CGPathRelease(path);

  dc->clip_x1 = (CGFloat)x1;
  dc->clip_y1 = (CGFloat)y1;
  dc->clip_x2 = (CGFloat)x2;
  dc->clip_y2 = (CGFloat)y2;
}

IUP_SDK_API void iupdrvDrawResetClip(IdrawCanvas* dc)
{
  if (dc->clip_state == 1)
  {
    CGContextRestoreGState(dc->cgContext);
    iupCocoaDrawApplyTransform(dc, dc->clip_transform, dc->user_transform);
    dc->clip_state = 0;
  }

  dc->clip_x1 = 0;
  dc->clip_y1 = 0;
  dc->clip_x2 = 0;
  dc->clip_y2 = 0;
}

#ifdef GNUSTEP
static CGFloat cocoaDrawGnustepTextWidth(CGContextRef cg_context, const char* text, int len)
{
  CGPoint pos;
  if (len <= 0)
    return 0;
  CGContextSaveGState(cg_context);
  CGContextClipToRect(cg_context, CGRectZero);
  CGContextSetTextPosition(cg_context, 0, 0);
  CGContextShowText(cg_context, text, len);
  pos = CGContextGetTextPosition(cg_context);
  CGContextRestoreGState(cg_context);
  return pos.x;
}

static int cocoaDrawGnustepUtf8Back(const char* text, int n)
{
  n--;
  while (n > 0 && ((unsigned char)text[n] & 0xC0) == 0x80)
    n--;
  return n;
}

static int cocoaDrawGnustepFitWidth(CGContextRef cg_context, const char* text, int len, CGFloat width, int wrap)
{
  int n = len;
  if (cocoaDrawGnustepTextWidth(cg_context, text, len) <= width)
    return len;

  while (n > 0)
  {
    n = cocoaDrawGnustepUtf8Back(text, n);
    if (cocoaDrawGnustepTextWidth(cg_context, text, n) <= width)
      break;
  }

  if (wrap)
  {
    int k = n;
    while (k > 0 && text[k] != ' ')
      k--;
    if (k > 0)
      n = k;
  }

  if (n == 0)
  {
    n = 1;
    while (n < len && ((unsigned char)text[n] & 0xC0) == 0x80)
      n++;
  }
  return n;
}
#endif

IUP_SDK_API void iupdrvDrawText(IdrawCanvas* dc, const char* text, int len, int x, int y, int w, int h, long color, const char* font, int flags, double text_orientation)
{
  if (!text || (len == 0 && text[0] == '\0'))
    return;

  @autoreleasepool {
    CGContextRef cg_context = dc->cgContext;
    CGContextSaveGState(cg_context);

    NSGraphicsContext* temp_ns_context = [NSGraphicsContext graphicsContextWithCGContext:cg_context flipped:YES];
    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:temp_ns_context];

    IupCocoaFont* iupFont = (font && *font != '\0') ? iupcocoaFindFont(font) : iupcocoaGetFont(dc->ih);
    if (!iupFont)
    {
      [NSGraphicsContext restoreGraphicsState];
      CGContextRestoreGState(cg_context);
      return;
    }

    NSMutableDictionary* attributes = [[iupFont.attributeDictionary mutableCopy] autorelease];

    unsigned char r = iupDrawRed(color);
    unsigned char g = iupDrawGreen(color);
    unsigned char b = iupDrawBlue(color);
    unsigned char a = iupDrawAlpha(color);
    NSColor* ns_color = [NSColor colorWithSRGBRed:r/255.0 green:g/255.0 blue:b/255.0 alpha:a/255.0];
    [attributes setObject:ns_color forKey:NSForegroundColorAttributeName];

    NSMutableParagraphStyle* pStyle = [[[NSMutableParagraphStyle alloc] init] autorelease];
    if (flags & IUP_DRAW_RIGHT)
      pStyle.alignment = NSTextAlignmentRight;
    else if (flags & IUP_DRAW_CENTER)
      pStyle.alignment = NSTextAlignmentCenter;
    else
      pStyle.alignment = NSTextAlignmentLeft;

    if (flags & IUP_DRAW_WRAP)
      pStyle.lineBreakMode = NSLineBreakByWordWrapping;
    else if (flags & IUP_DRAW_ELLIPSIS)
      pStyle.lineBreakMode = NSLineBreakByTruncatingTail;
    else
      pStyle.lineBreakMode = NSLineBreakByClipping;

    [attributes setObject:pStyle forKey:NSParagraphStyleAttributeName];

    NSString* ns_string = len > 0 ?
      [[[NSString alloc] initWithBytes:text length:len encoding:NSUTF8StringEncoding] autorelease] :
      iupcocoaStrToNSString(text);

    int layout_w = w;
    int layout_h = h;
    int layout_center = flags & IUP_DRAW_LAYOUTCENTER;

    if (text_orientation)
      iupDrawGetTextSize(dc->ih, text, len, &layout_w, &layout_h, 0);

#ifdef GNUSTEP
    if (flags & IUP_DRAW_CLIP)
      CGContextClipToRect(cg_context, CGRectMake(x, y, w, h));

    if (text_orientation != 0.0)
    {
      CGFloat px = layout_center ? x + w / 2.0 : x;
      CGFloat py = layout_center ? y + h / 2.0 : y;
      CGContextTranslateCTM(cg_context, px, py);
      CGContextRotateCTM(cg_context, -text_orientation * M_PI / 180.0);
      CGContextTranslateCTM(cg_context, -px, -py);
    }
#else
    if (flags & IUP_DRAW_CLIP)
    {
      [NSBezierPath clipRect:NSMakeRect(x, y, w, h)];
    }

    if (text_orientation != 0.0)
    {
      NSAffineTransform* transform = [NSAffineTransform transform];

      if (layout_center)
      {
        NSPoint center = NSMakePoint(x + w / 2.0, y + h / 2.0);
        [transform translateXBy:center.x yBy:center.y];
        [transform rotateByDegrees:-text_orientation];
        [transform translateXBy:-center.x yBy:-center.y];
      }
      else
      {
        [transform translateXBy:x yBy:y];
        [transform rotateByDegrees:-text_orientation];
        [transform translateXBy:-x yBy:-y];
      }

      [transform concat];
    }
#endif

#ifdef GNUSTEP
    /* Opal's NSLayoutManager path yields zero glyphs; use the Quartz text API directly */
    {
      CGFloat draw_x = x;
      CGFloat draw_y = y;
      if (text_orientation && layout_center)
      {
        draw_x = x + (w - layout_w) / 2.0;
        draw_y = y + (h - layout_h) / 2.0;
      }

      CGFloat ascent = (CGFloat)[iupFont ascent];
      if (ascent <= 0) ascent = (CGFloat)[iupFont fontSize] * 0.8;
      CGFloat line_height = (CGFloat)[iupFont charHeight];
      if (line_height <= 0) line_height = (CGFloat)[iupFont fontSize] * 1.2;

      NSString* face = [iupFont typeFace];
      CGFloat size = (CGFloat)[iupFont fontSize];
      if (size <= 0) size = 12;
      const char* c_face = face ? [face UTF8String] : "Helvetica";

      const char* cstr = [ns_string UTF8String];
      if (cstr)
      {
        const char* p = cstr;
        const char* end = cstr + strlen(cstr);
        CGFloat baseline_y = (CGFloat)dc->h - (draw_y + ascent);

        CGContextSaveGState(cg_context);
        /* Undo Y-down CTM; place the baseline in Y-up space. */
        CGContextScaleCTM(cg_context, 1.0, -1.0);
        CGContextTranslateCTM(cg_context, 0.0, -(CGFloat)dc->h);

        CGContextSelectFont(cg_context, c_face, size, kCGEncodingMacRoman);
        CGContextSetRGBFillColor(cg_context, r/255.0, g/255.0, b/255.0, a/255.0);
        CGContextSetTextDrawingMode(cg_context, kCGTextFill);

        while (p <= end)
        {
          const char* q = (const char*)memchr(p, '\n', end - p);
          const char* line_end = q ? q : end;
          const char* seg = p;

          do
          {
            int seg_len = (int)(line_end - seg);
            int take = seg_len;
            int dots = 0;

            if ((flags & IUP_DRAW_WRAP) && layout_w > 0)
              take = cocoaDrawGnustepFitWidth(cg_context, seg, seg_len, layout_w, 1);
            else if ((flags & IUP_DRAW_ELLIPSIS) && layout_w > 0 && cocoaDrawGnustepTextWidth(cg_context, seg, seg_len) > layout_w)
            {
              take = cocoaDrawGnustepFitWidth(cg_context, seg, seg_len, layout_w - cocoaDrawGnustepTextWidth(cg_context, "...", 3), 0);
              dots = 1;
            }

            CGFloat line_w = cocoaDrawGnustepTextWidth(cg_context, seg, take) + (dots ? cocoaDrawGnustepTextWidth(cg_context, "...", 3) : 0);
            CGFloat line_x = draw_x;
            if (flags & IUP_DRAW_RIGHT)
              line_x = draw_x + (layout_w - line_w);
            else if (flags & IUP_DRAW_CENTER)
              line_x = draw_x + (layout_w - line_w) / 2.0;

            CGContextShowTextAtPoint(cg_context, line_x, baseline_y, seg, take);
            if (dots)
              CGContextShowText(cg_context, "...", 3);
            baseline_y -= line_height;

            if (dots)
              break;
            seg += take;
            while (seg < line_end && *seg == ' ')
              seg++;
          } while (seg < line_end);

          if (!q)
            break;
          p = q + 1;
        }

        CGContextRestoreGState(cg_context);
      }
    }
#else
    if ((flags & IUP_DRAW_CLIP) || (flags & IUP_DRAW_WRAP) || (flags & IUP_DRAW_ELLIPSIS))
    {
      NSRect text_rect;
      if (text_orientation && layout_center)
        text_rect = NSMakeRect(x + (w - layout_w) / 2.0, y + (h - layout_h) / 2.0, layout_w, layout_h);
      else
        text_rect = NSMakeRect(x, y, layout_w, layout_h);
      [ns_string drawInRect:text_rect withAttributes:attributes];
    }
    else
    {
      NSPoint draw_point;
      if (text_orientation && layout_center)
        draw_point = NSMakePoint(x + (w - layout_w) / 2.0, y + (h - layout_h) / 2.0);
      else
        draw_point = NSMakePoint(x, y);

      if (!(text_orientation && layout_center) && (flags & (IUP_DRAW_RIGHT | IUP_DRAW_CENTER)))
      {
        NSSize text_size = [ns_string sizeWithAttributes:attributes];
        CGFloat text_w = ceil(text_size.width);
        if (w > 0)
          draw_point.x += (flags & IUP_DRAW_RIGHT) ? w - text_w : (w - text_w) / 2.0;
        [ns_string drawInRect:NSMakeRect(draw_point.x, draw_point.y, text_w, ceil(text_size.height)) withAttributes:attributes];
      }
      else
        [ns_string drawAtPoint:draw_point withAttributes:attributes];
    }
#endif

    [NSGraphicsContext restoreGraphicsState];
    CGContextRestoreGState(cg_context);
  }
}

#ifdef GNUSTEP
static void cocoaDrawFreeBitmapData(void* info, const void* data, size_t size)
{
  (void)info;
  (void)size;
  free((void*)data);
}
#endif

IUP_SDK_API int iupdrvDrawBitmap(IdrawCanvas* dc, const unsigned char* data, int width, int height, int stride, int x, int y, int w, int h, int quality)
{
  CGContextRef cg_context = dc->cgContext;
  CGColorSpaceRef cs;
  CGDataProviderRef provider;
  CGImageRef image;

  if (!cg_context || __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__)
    return 0;

  cs = iupcocoaGetRGBColorSpace();
#ifdef GNUSTEP
  {
    unsigned char* rgba = (unsigned char*)malloc((size_t)width * height * 4);
    int line, col;
    if (!rgba)
      return 0;
    for (line = 0; line < height; line++)
    {
      const unsigned char* sp = data + (size_t)line * stride;
      unsigned char* dp = rgba + (size_t)line * width * 4;
      for (col = 0; col < width; col++, sp += 4, dp += 4)
      {
        dp[0] = sp[2];
        dp[1] = sp[1];
        dp[2] = sp[0];
        dp[3] = 255;
      }
    }
    provider = CGDataProviderCreateWithData(NULL, rgba, (size_t)width * height * 4, cocoaDrawFreeBitmapData);
    image = CGImageCreate(width, height, 8, 32, (size_t)width * 4, cs, kCGImageAlphaLast | kCGBitmapByteOrder32Big, provider, NULL, false, kCGRenderingIntentDefault);
  }
#else
  provider = CGDataProviderCreateWithData(NULL, data, (size_t)stride * (height - 1) + (size_t)width * 4, NULL);
  image = CGImageCreate(width, height, 8, 32, stride, cs, kCGImageAlphaNoneSkipFirst | kCGBitmapByteOrder32Little, provider, NULL, false, kCGRenderingIntentDefault);
#endif
  CGDataProviderRelease(provider);
  if (!image)
    return 0;

  CGContextSaveGState(cg_context);
  CGContextSetInterpolationQuality(cg_context, quality == IUP_DRAW_IMAGE_NEAREST ? kCGInterpolationNone : kCGInterpolationDefault);
  CGContextTranslateCTM(cg_context, x, y + h);
  CGContextScaleCTM(cg_context, 1.0, -1.0);
  CGContextDrawImage(cg_context, CGRectMake(0, 0, w, h), image);
  CGContextRestoreGState(cg_context);
  CGImageRelease(image);
  return 1;
}

IUP_SDK_API void iupdrvDrawImage(IdrawCanvas* dc, const char* name, int make_inactive, const char* bgcolor, long tint, int opacity, int x, int y, int w, int h, int sx, int sy, int sw, int sh, int quality)
{
  NSImage* user_image = (NSImage*)iupImageGetImageTint(name, dc->ih, make_inactive, bgcolor, tint);
  if (!user_image)
    return;

  @autoreleasepool {
    NSSize image_size = [user_image size];
    CGFloat scale = 1.0;
    for (NSImageRep* r in [user_image representations])
    {
      if ([r isKindOfClass:[NSBitmapImageRep class]] && image_size.width > 0)
      {
        scale = [r pixelsWide] / image_size.width;
        break;
      }
    }
    if (sw <= 0 || sh <= 0)
    {
      sx = 0;
      sy = 0;
      sw = iupRound(image_size.width * scale);
      sh = iupRound(image_size.height * scale);
    }
    if (w == -1 || w == 0) w = iupRound(sw / scale);
    if (h == -1 || h == 0) h = iupRound(sh / scale);

    CGContextRef cg_context = dc->cgContext;

#ifdef GNUSTEP
    /* GNUstep's -[NSImage drawInRect:] composites through Opal and yields nothing on a CGBitmapContext, so build a CGImage and draw that */
    {
      NSBitmapImageRep* rep = nil;
      for (NSImageRep* r in [user_image representations])
      {
        if ([r isKindOfClass:[NSBitmapImageRep class]]) { rep = (NSBitmapImageRep*)r; break; }
      }
      if (!rep) return;

      NSInteger bpr = [rep bytesPerRow];
      NSInteger bpp = [rep bitsPerPixel];
      NSInteger bps = [rep bitsPerSample];
      NSInteger spp = [rep samplesPerPixel];
      unsigned char* data = [rep bitmapData];
      if (!data) return;

      CGColorSpaceRef cs = iupcocoaGetRGBColorSpace();
      CGBitmapInfo info;
      if (spp == 4)
        info = kCGImageAlphaLast | kCGBitmapByteOrder32Big;
      else
        info = kCGImageAlphaNone | kCGBitmapByteOrder32Big;

      CGDataProviderRef provider = CGDataProviderCreateWithData(NULL, data, bpr * [rep pixelsHigh], NULL);
      CGImageRef cgimg = CGImageCreate([rep pixelsWide], [rep pixelsHigh], bps, bpp, bpr,
                                        cs, info, provider, NULL, false, kCGRenderingIntentDefault);
      CGDataProviderRelease(provider);

      if (cgimg)
      {
        CGImageRef sub_img = NULL;
        if (sx != 0 || sy != 0 || sw != (int)CGImageGetWidth(cgimg) || sh != (int)CGImageGetHeight(cgimg))
        {
          sub_img = CGImageCreateWithImageInRect(cgimg, CGRectMake(sx, sy, sw, sh));
          if (sub_img)
          {
            CGImageRelease(cgimg);
            cgimg = sub_img;
          }
        }

        /* the CTM is Y-down while CGContextDrawImage assumes Y-up, so flip locally */
        CGContextSaveGState(cg_context);
        CGContextSetInterpolationQuality(cg_context, quality == IUP_DRAW_IMAGE_NEAREST ? kCGInterpolationNone : kCGInterpolationDefault);
        if (opacity < 255)
          CGContextSetAlpha(cg_context, opacity / 255.0);
        CGContextTranslateCTM(cg_context, x, y + h);
        CGContextScaleCTM(cg_context, 1.0, -1.0);
        CGContextDrawImage(cg_context, CGRectMake(0, 0, w, h), cgimg);
        CGContextRestoreGState(cg_context);
        CGImageRelease(cgimg);
      }
    }
#else
    CGContextSaveGState(cg_context);

    NSGraphicsContext* temp_ns_context = [NSGraphicsContext graphicsContextWithCGContext:cg_context flipped:YES];
    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:temp_ns_context];

    [temp_ns_context setImageInterpolation:quality == IUP_DRAW_IMAGE_NEAREST ? NSImageInterpolationNone : NSImageInterpolationDefault];

    CGRect target_rect = CGRectMake(x, y, w, h);
    /* fromRect is in the image's Y-up space */
    NSRect from_rect = NSMakeRect(sx / scale, image_size.height - (sy + sh) / scale, sw / scale, sh / scale);
    [user_image drawInRect:target_rect fromRect:from_rect operation:NSCompositingOperationSourceOver fraction:opacity / 255.0 respectFlipped:YES hints:nil];

    [NSGraphicsContext restoreGraphicsState];
    CGContextRestoreGState(cg_context);
#endif
  }
}

IUP_SDK_API void iupdrvDrawSelectRect(IdrawCanvas* dc, int x1, int y1, int x2, int y2)
{
  iupDrawCheckSwapCoord(x1, x2);
  iupDrawCheckSwapCoord(y1, y2);

  CGRect iup_rect = CGRectMake(x1, y1, x2 - x1 + 1, y2 - y1 + 1);

  CGColorRef select_color = iupCocoaDrawCreateColor(iupDrawColor(0, 0, 255, 153));
  CGContextSetFillColorWithColor(dc->cgContext, select_color);
  CGContextFillRect(dc->cgContext, iup_rect);
}

IUP_SDK_API void iupdrvDrawFocusRect(IdrawCanvas* dc, int x1, int y1, int x2, int y2)
{
  iupDrawCheckSwapCoord(x1, x2);
  iupDrawCheckSwapCoord(y1, y2);

  if (iupAttribGetBoolean(dc->ih, "NATIVEFOCUSRING"))
  {
    dc->draw_focus = 1;
    dc->focus_transform = dc->user_transform;
    dc->focus_x1 = x1;
    dc->focus_y1 = y1;
    dc->focus_x2 = x2;
    dc->focus_y2 = y2;
  }
  else
  {
    CGContextRef cg_context = dc->cgContext;
    CGContextSaveGState(cg_context);

    CGRect iup_rect = CGRectMake(x1, y1, x2 - x1 + 1, y2 - y1 + 1);
    CGFloat dashes[2] = { 1.0, 1.0 };
    CGColorRef focus_color = iupCocoaDrawCreateColor(iupDrawColor(0, 0, 0, 224));

    CGContextSetStrokeColorWithColor(cg_context, focus_color);
    CGContextSetLineWidth(cg_context, 1.0);
    CGContextSetLineDash(cg_context, 0, dashes, 2);
    CGContextStrokeRect(cg_context, CGRectInset(iup_rect, 0.5, 0.5));

    CGContextRestoreGState(cg_context);
  }
}

IUP_SDK_API void iupdrvDrawLinearGradient(IdrawCanvas* dc, int x1, int y1, int x2, int y2, double angle, const long* colors, const float* offsets, int count)
{
  CGContextRef cg_context = dc->cgContext;
  CGColorSpaceRef colorSpace = iupcocoaGetRGBColorSpace();

  iupDrawCheckSwapCoord(x1, x2);
  iupDrawCheckSwapCoord(y1, y2);

  CGFloat components[IUP_GRADIENT_MAX_STOPS * 4];
  CGFloat locations[IUP_GRADIENT_MAX_STOPS];
  for (int i = 0; i < count; i++)
  {
    components[i*4+0] = iupDrawRed(colors[i]) / 255.0f;
    components[i*4+1] = iupDrawGreen(colors[i]) / 255.0f;
    components[i*4+2] = iupDrawBlue(colors[i]) / 255.0f;
    components[i*4+3] = iupDrawAlpha(colors[i]) / 255.0f;
    locations[i] = offsets[i];
  }

  CGGradientRef gradient = CGGradientCreateWithColorComponents(colorSpace, components, locations, count);

  CGFloat rad = -angle * M_PI / 180.0f;

  CGFloat w = (CGFloat)(x2 - x1);
  CGFloat h = (CGFloat)(y2 - y1);
  CGFloat cx_ = x1 + w / 2.0f;
  CGFloat cy_ = y1 + h / 2.0f;

  CGPoint start = CGPointMake(cx_ - (w * cos(rad)) / 2.0f, cy_ - (h * sin(rad)) / 2.0f);
  CGPoint end = CGPointMake(cx_ + (w * cos(rad)) / 2.0f, cy_ + (h * sin(rad)) / 2.0f);

#ifdef GNUSTEP
  {
    int iw = (int)w, ih = (int)h;
    if (iw > 0 && ih > 0)
    {
      size_t bpr = 4 * iw;
      unsigned char* tmp = calloc((size_t)ih * bpr, 1);
      if (tmp)
      {
        CGContextRef tctx = CGBitmapContextCreate(tmp, iw, ih, 8, bpr, colorSpace,
                                                   kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
        if (tctx)
        {
          CGPoint tstart = CGPointMake(start.x - x1, start.y - y1);
          CGPoint tend   = CGPointMake(end.x   - x1, end.y   - y1);
          CGContextDrawLinearGradient(tctx, gradient, tstart, tend,
                                       kCGGradientDrawsBeforeStartLocation | kCGGradientDrawsAfterEndLocation);
          CGImageRef img = CGBitmapContextCreateImage(tctx);
          if (img)
          {
            CGContextSaveGState(cg_context);
            CGContextTranslateCTM(cg_context, x1, y1 + h);
            CGContextScaleCTM(cg_context, 1.0, -1.0);
            CGContextDrawImage(cg_context, CGRectMake(0, 0, w, h), img);
            CGContextRestoreGState(cg_context);
            CGImageRelease(img);
          }
          CGContextRelease(tctx);
        }
        free(tmp);
      }
    }
  }
#else
  CGContextSaveGState(cg_context);
  CGContextClipToRect(cg_context, CGRectMake(x1, y1, w, h));

  CGContextDrawLinearGradient(cg_context, gradient, start, end, kCGGradientDrawsBeforeStartLocation | kCGGradientDrawsAfterEndLocation);

  CGContextRestoreGState(cg_context);
#endif

  CGGradientRelease(gradient);
}

IUP_SDK_API void iupdrvDrawRadialGradient(IdrawCanvas* dc, int cx, int cy, int radius, const long* colors, const float* offsets, int count)
{
  CGContextRef cg_context = dc->cgContext;
  CGColorSpaceRef colorSpace = iupcocoaGetRGBColorSpace();

  long colorEdge = colors[count - 1];
  CGFloat components[IUP_GRADIENT_MAX_STOPS * 4];
  CGFloat locations[IUP_GRADIENT_MAX_STOPS];
  int i;
  for (i = 0; i < count; i++)
  {
    components[i*4+0] = iupDrawRed(colors[i]) / 255.0f;
    components[i*4+1] = iupDrawGreen(colors[i]) / 255.0f;
    components[i*4+2] = iupDrawBlue(colors[i]) / 255.0f;
    components[i*4+3] = iupDrawAlpha(colors[i]) / 255.0f;
    locations[i] = offsets[i];
  }

  CGGradientRef gradient = CGGradientCreateWithColorComponents(colorSpace, components, locations, count);

  CGPoint center = CGPointMake(cx, cy);
  CGRect circleRect = CGRectMake(cx - radius, cy - radius, 2 * radius, 2 * radius);

#ifdef GNUSTEP
  {
    int iw = 2 * radius;
    int ih = 2 * radius;
    if (iw > 0 && ih > 0)
    {
      size_t bpr = 4 * iw;
      unsigned char* tmp = calloc((size_t)ih * bpr, 1);
      if (tmp)
      {
        CGContextRef tctx = CGBitmapContextCreate(tmp, iw, ih, 8, bpr, colorSpace,
                                                   kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
        if (tctx)
        {
          CGRect localCircle = CGRectMake(0, 0, iw, ih);
          CGPoint localCenter = CGPointMake(radius, radius);

          CGContextBeginPath(tctx);
          iupCocoaAddEllipseInRect(tctx, localCircle);
          CGContextSetRGBFillColor(tctx,
                                    iupDrawRed(colorEdge) / 255.0f,
                                    iupDrawGreen(colorEdge) / 255.0f,
                                    iupDrawBlue(colorEdge) / 255.0f,
                                    iupDrawAlpha(colorEdge) / 255.0f);
          CGContextFillPath(tctx);

          CGContextBeginPath(tctx);
          iupCocoaAddEllipseInRect(tctx, localCircle);
          CGContextClip(tctx);
          CGContextDrawRadialGradient(tctx, gradient, localCenter, 0, localCenter, radius, 0);

          CGImageRef img = CGBitmapContextCreateImage(tctx);
          if (img)
          {
            CGContextSaveGState(cg_context);
            CGContextTranslateCTM(cg_context, cx - radius, cy + radius);
            CGContextScaleCTM(cg_context, 1.0, -1.0);
            CGContextDrawImage(cg_context, CGRectMake(0, 0, iw, ih), img);
            CGContextRestoreGState(cg_context);
            CGImageRelease(img);
          }
          CGContextRelease(tctx);
        }
        free(tmp);
      }
    }
  }
#else
  CGContextSaveGState(cg_context);

  CGContextBeginPath(cg_context);
  CGContextAddEllipseInRect(cg_context, circleRect);
  CGContextSetRGBFillColor(cg_context,
                           iupDrawRed(colorEdge) / 255.0f,
                           iupDrawGreen(colorEdge) / 255.0f,
                           iupDrawBlue(colorEdge) / 255.0f,
                           iupDrawAlpha(colorEdge) / 255.0f);
  CGContextFillPath(cg_context);

  CGContextDrawRadialGradient(cg_context, gradient, center, 0, center, radius, 0);

  CGContextRestoreGState(cg_context);
#endif

  (void)circleRect;
  (void)center;

  CGGradientRelease(gradient);
}

static void iCocoaCopyPremulToRgba(unsigned char* dst, const unsigned char* src, int w, int h, int src_stride)
{
  int x, y;
  for (y = 0; y < h; y++)
  {
    const unsigned char* src_line = src + y * src_stride;
    unsigned char* dst_line = dst + y * w * 4;
    for (x = 0; x < w; x++)
    {
      unsigned char r = src_line[x * 4 + 0];
      unsigned char g = src_line[x * 4 + 1];
      unsigned char b = src_line[x * 4 + 2];
      unsigned char a = src_line[x * 4 + 3];

      if (a != 0 && a != 255)
      {
        r = (unsigned char)((r * 255) / a);
        g = (unsigned char)((g * 255) / a);
        b = (unsigned char)((b * 255) / a);
      }

      dst_line[x * 4 + 0] = r;
      dst_line[x * 4 + 1] = g;
      dst_line[x * 4 + 2] = b;
      dst_line[x * 4 + 3] = a;
    }
  }
}

static int iCocoaBufferGetImageData(NSBitmapImageRep* buffer, unsigned char* data, int w, int h)
{
  unsigned char* src = [buffer bitmapData];
  int buf_w = (int)[buffer pixelsWide];
  int buf_h = (int)[buffer pixelsHigh];
  int stride = (int)[buffer bytesPerRow];
  double scale_x = [buffer size].width > 0 ? buf_w / [buffer size].width : 1;
  double scale_y = [buffer size].height > 0 ? buf_h / [buffer size].height : 1;
  unsigned char* sampled;
  int x, y;

  if (!src || buf_w <= 0 || buf_h <= 0)
    return 0;

  if (scale_x == 1 && scale_y == 1 && buf_w >= w && buf_h >= h)
  {
    iCocoaCopyPremulToRgba(data, src, w, h, stride);
    return 1;
  }

  sampled = (unsigned char*)malloc((size_t)w * h * 4);
  if (!sampled)
    return 0;

  for (y = 0; y < h; y++)
  {
    int sy1 = (int)(y * scale_y), sy2 = (int)((y + 1) * scale_y);
    if (sy2 <= sy1) sy2 = sy1 + 1;
    if (sy2 > buf_h) sy2 = buf_h;
    for (x = 0; x < w; x++)
    {
      int sx1 = (int)(x * scale_x), sx2 = (int)((x + 1) * scale_x);
      unsigned int sum[4] = {0, 0, 0, 0}, count = 0;
      int sx, sy, c;
      if (sx2 <= sx1) sx2 = sx1 + 1;
      if (sx2 > buf_w) sx2 = buf_w;
      for (sy = sy1; sy < sy2; sy++)
      {
        const unsigned char* p = src + (size_t)sy * stride + (size_t)sx1 * 4;
        for (sx = sx1; sx < sx2; sx++, p += 4, count++)
          for (c = 0; c < 4; c++)
            sum[c] += p[c];
      }
      for (c = 0; c < 4; c++)
        sampled[((size_t)y * w + x) * 4 + c] = (unsigned char)(count ? (sum[c] + count / 2) / count : 0);
    }
  }

  iCocoaCopyPremulToRgba(data, sampled, w, h, w * 4);
  free(sampled);
  return 1;
}

IUP_SDK_API int iupdrvDrawGetImageData(IdrawCanvas* dc, unsigned char* data)
{
  NSBitmapImageRep* buffer = (NSBitmapImageRep*)iupAttribGet(dc->ih, "_IUPCOCOA_CANVAS_BUFFER");
  if (!buffer)
    return 0;

  CGContextFlush(dc->cgContext);

  return iCocoaBufferGetImageData(buffer, data, (int)dc->w, (int)dc->h);
}

IUP_SDK_API int iupdrvCanvasGetImageData(Ihandle* ih, unsigned char* data, int w, int h)
{
  NSBitmapImageRep* buffer = (NSBitmapImageRep*)iupAttribGet(ih, "_IUPCOCOA_CANVAS_BUFFER");
  if (!buffer)
    return 0;

  return iCocoaBufferGetImageData(buffer, data, w, h);
}
