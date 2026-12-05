## IupDraw

Functions to draw in an [IupCanvas](../elem/iup_canvas.md) or an [IupBackgroundBox](../elem/iup_backgroundbox.md), from inside their ACTION callback.
They also draw the pages of an [IupPrintDlg](../dlg/iup_printdlg.md), from inside its PRINTPAGE_CB callback.
To redraw at any other time, call [IupUpdate](../func/iup_update.md) or [IupRedraw](../func/iup_redraw.md).

In C/C++, the functions are declared in "iupdraw.h".

Internally, IupDraw uses several drawing APIs depending on the platform:
- **Windows (Win32)**: Direct2D or GDI+ via WinDrawLib
- **Windows (WinUI)**: Direct2D
- **GTK 3 / GTK 4**: Cairo
- **macOS**: CoreGraphics
- **iOS**: CoreGraphics
- **Qt**: QPainter
- **FLTK**: FLTK offscreen drawing (fl_draw)
- **EFL**: Efl.Canvas.VG (vector graphics)
- **Motif**: X11 (Xlib + XRender)
- **Android**: android.graphics.Canvas
- **Haiku**: BView attached to an offscreen BBitmap (Interface Kit)
- **WebAssembly**: Canvas 2D

The canvas has a read-only attribute called **DRAWDRIVER** that returns the active backend: D2D, GDI+, CAIRO, COCOA, COCOATOUCH, QT, FLTK, EFL_VG, X11, ANDROID, HAIKU or CANVAS2D.

### Control

All other functions can be called only between calls to DrawBegin and DrawEnd.

    void IupDrawBegin(Ihandle* ih);

Initializes the drawing process.

    void IupDrawEnd(Ihandle* ih);

Terminates the drawing process and draws on screen.

    void IupDrawSave(Ihandle* ih);
    void IupDrawRestore(Ihandle* ih);

Saves or restores the current transform, clipping region, source and `DRAW*` attributes. States can be nested. IupDrawRestore does nothing when there is no saved state. The current path is not saved.

    void IupDrawSaveLayer(Ihandle* ih, int alpha);

Same as IupDrawSave, and also starts a group. Everything drawn until the matching IupDrawRestore is composited onto the canvas as one image with opacity **alpha** (0-255), so overlapping shapes inside the group do not blend with each other. The group is composited through the clipping region active when IupDrawSaveLayer was called. Layers can be nested. IupDrawEnd closes the layers still open. IupDrawGetImage returns NULL while a layer is open.

    void IupDrawTransform(Ihandle* ih, double a, double b, double c, double d, double e, double f);
    void IupDrawSetTransform(Ihandle* ih, double a, double b, double c, double d, double e, double f);

Multiplies or replaces the current transform. Coordinates are transformed as `x' = a*x + c*y + e` and `y' = b*x + d*y + f`. IupDrawTransform post-multiplies the current transform. Non-finite and non-invertible matrices are ignored.

    void IupDrawResetTransform(Ihandle* ih);

Resets the current transform to the identity matrix.

    void IupDrawGetTransform(Ihandle* ih, double* a, double* b, double* c, double* d, double* e, double* f);

Returns the current transform. In C, unwanted values can be NULL.

    void IupDrawTranslate(Ihandle* ih, double tx, double ty);
    void IupDrawScale(Ihandle* ih, double sx, double sy);
    void IupDrawRotate(Ihandle* ih, double angle);

Post-multiplies the current transform by a translation, scale or rotation. The rotation angle is in degrees and counterclockwise.

Transforms affect primitives, paths, text, images, sources and clipping regions. A clipping region keeps the transform active when it was set. IupDrawGetSize, IupDrawGetTextSize and IupDrawGetTextMetrics return untransformed values. IupDrawParentBackground ignores the current transform.
In EFL and FLTK, the line width is scaled uniformly by the square root of the transform determinant.
In Motif, transforms require the X11 RENDER extension.

    void IupDrawSetClipRect(Ihandle* ih, int x1, int y1, int x2, int y2);

Defines a rectangular clipping region.

    void IupDrawSetClipRoundedRect(Ihandle* ih, int x1, int y1, int x2, int y2, int corner_radius);

Defines a rounded rectangular clipping region.

    void IupDrawResetClip(Ihandle* ih);

Resets the clipping area to none.

    void IupDrawGetClipRect(Ihandle* ih, int *x1, int *y1, int *x2, int *y2);

Returns the previous rectangular clipping region set by IupDrawSetClipRect, if clipping was reset returns 0 in all values. The rectangle is returned as it was set, in the coordinates of the transform active when it was set. After IupDrawSetClipPath it returns the bounding rectangle of the path.

### Primitives

The primitives color is controlled by the attribute **DRAWCOLOR**.  Default: "0 0 0".
The alpha component is also supported, if not specified 255 (opaque) is assumed.
In Motif, alpha requires the X11 RENDER extension (text alpha only in the Xft build).
In FLTK, alpha blending requires the Cairo-based build, otherwise colors are pre-blended with the theme background.

Rectangle, Arc, Ellipse and Polygon can be filled or stroked. When stroked, the line style can be continuous, dashed or dotted.
These are controlled by the attribute **DRAWSTYLE**.
It can have values: FILL, STROKE, STROKE_DASH, STROKE_DOT, STROKE_DASH_DOT or STROKE_DASH_DOT_DOT.
Default: STROKE. The FILL value when set before the DrawLine has the same effect as STROKE.

The line width default is 1, but it can be controlled by the **DRAWLINEWIDTH** attribute.

The line ends and corners are controlled by the **DRAWLINECAP** and **DRAWLINEJOIN** attributes.
DRAWLINECAP can have values: BUTT, ROUND or SQUARE. Default: BUTT.
DRAWLINEJOIN can have values: MITER, ROUND or BEVEL. Default: MITER. The miter limit is 10.

The **DRAWDASH** attribute replaces the DRAWSTYLE pattern with a custom one, a list of dash and gap lengths, as in "10 4 2 4".
From 2 to 16 lengths. An odd count is repeated to make it even, and above 8 lengths the last one is dropped instead.
When set, every stroke is dashed, including DRAWSTYLE=STROKE. Default: NULL, the pattern comes from DRAWSTYLE.

The **DRAWDASHOFFSET** attribute is the distance into the pattern where the first dash starts. Default: 0.
Not supported in EFL and FLTK.

Dash lengths and the dash offset are in the coordinates of the current transform.

    void IupDrawParentBackground(Ihandle* ih);

Fills the canvas with the native parent background color.

    void IupDrawLine(Ihandle* ih, int x1, int y1, int x2, int y2);

Draws a line including start and end points.

    void IupDrawRectangle(Ihandle* ih, int x1, int y1, int x2, int y2);

Draws a rectangle including start and end points.

    void IupDrawRoundedRectangle(Ihandle* ih, int x1, int y1, int x2, int y2, int corner_radius);

Draws a rounded rectangle with the given corner radius.

    void IupDrawArc(Ihandle* ih, int x1, int y1, int x2, int y2, double a1, double a2);

Draws an arc inside a rectangle between the two angles in degrees.
When filled will draw a pie shape with the vertex at the center of the rectangle.
Angles are counterclockwise relative to the 3 o'clock position.

    void IupDrawEllipse(Ihandle* ih, int x1, int y1, int x2, int y2);

Draws an ellipse inscribed in the given rectangle.

    void IupDrawPolygon(Ihandle* ih, int* points, int count);

Draws a polygon. Coordinates are stored in the array in the sequence: x1, y1, x2, y2, ... A filled polygon uses the winding rule.

    void IupDrawPixel(Ihandle* ih, int x, int y);

Draws a single pixel at the given position.

    void IupDrawBezier(Ihandle* ih, int x1, int y1, int x2, int y2, int x3, int y3, int x4, int y4);

Draws a cubic Bezier curve from (x1,y1) to (x4,y4) with control points (x2,y2) and (x3,y3).

    void IupDrawQuadraticBezier(Ihandle* ih, int x1, int y1, int x2, int y2, int x3, int y3);

Draws a quadratic Bezier curve from (x1,y1) to (x3,y3) with control point (x2,y2).

### Gradients

Gradient colors are passed as parameters, not controlled by DRAWCOLOR. Both colors also accept the alpha component in the "R G B A" format for translucent gradients.

    void IupDrawLinearGradient(Ihandle* ih, int x1, int y1, int x2, int y2, double angle, const char* color1, const char* color2);

Draws a linear gradient fill in the given rectangle.
The angle is in degrees and defines the gradient direction, counterclockwise relative to the 3 o'clock position like the other angles of the drawing functions: 0 is left to right, 90 is bottom to top and 270 is top to bottom.

    void IupDrawRadialGradient(Ihandle* ih, int cx, int cy, int radius, const char* colorCenter, const char* colorEdge);

Draws a radial gradient fill centered at (cx, cy) with the given radius.

    void IupDrawLinearGradientStops(Ihandle* ih, int x1, int y1, int x2, int y2, double angle, const char** colors, const float* offsets, int count);
    void IupDrawRadialGradientStops(Ihandle* ih, int cx, int cy, int radius, const char** colors, const float* offsets, int count);

Same as the two-color functions with **count** color stops, from 2 to 64. **offsets** is NULL or an array of **count** ascending positions in the 0-1 range. NULL uses evenly spaced stops. Colors accept an alpha component.

Two stops at the same offset produce a hard color edge.
In Qt, the last color at a duplicate offset is used.

### Paths and Sources

A path contains line, curve and arc segments. It is kept until IupDrawPathBegin or IupDrawEnd. The transform active when the path is filled, stroked or set as the clipping region applies to all of its segments.

    void IupDrawPathBegin(Ihandle* ih);

Creates an empty current path.

    void IupDrawPathMoveTo(Ihandle* ih, int x, int y);

Starts a new subpath at (x, y).

    void IupDrawPathLineTo(Ihandle* ih, int x, int y);

Adds a line from the current point to (x, y). With no current point, starts a new subpath at (x, y).

    void IupDrawPathCurveTo(Ihandle* ih, int x1, int y1, int x2, int y2, int x3, int y3);

Adds a cubic Bezier curve to (x3, y3), with control points (x1, y1) and (x2, y2).

    void IupDrawPathQuadTo(Ihandle* ih, int x1, int y1, int x2, int y2);

Adds a quadratic Bezier curve to (x2, y2), with control point (x1, y1).

    void IupDrawPathArcTo(Ihandle* ih, int cx, int cy, int rx, int ry, double a1, double a2);

Adds an elliptical arc centered at (cx, cy), with horizontal radius **rx** and vertical radius **ry**. The angles are in degrees and counterclockwise relative to the 3 o'clock position. A line connects the current point to the start of the arc.

    void IupDrawPathClose(Ihandle* ih);

Closes the current subpath with a line to its starting point.

    void IupDrawPathFill(Ihandle* ih, int rule);

Fills the current path with the current source. Open subpaths are closed before filling. **rule** can be IUP_DRAW_RULE_WINDING or IUP_DRAW_RULE_EVENODD.

    void IupDrawPathStroke(Ihandle* ih);

Strokes the current path with the current source. **DRAWSTYLE** controls the line style and **DRAWLINEWIDTH** controls the line width.

    void IupDrawSetClipPath(Ihandle* ih, int rule);

Sets the current path as the clipping region, replacing the previous clipping region. **rule** can be IUP_DRAW_RULE_WINDING or IUP_DRAW_RULE_EVENODD. IupDrawResetClip removes the clipping region.

    void IupDrawSetSourceSolid(Ihandle* ih, const char* color);

Sets a solid "R G B [A]" source for path drawing. Also sets **DRAWCOLOR**.

    void IupDrawSetSourceLinearGradient(Ihandle* ih, int x1, int y1, int x2, int y2, double angle, const char** colors, const float* offsets, int count);
    void IupDrawSetSourceRadialGradient(Ihandle* ih, int cx, int cy, int radius, const char** colors, const float* offsets, int count);

Sets a linear or radial gradient source for path drawing. The gradient geometry, colors, offsets and count have the same meaning as IupDrawLinearGradientStops and IupDrawRadialGradientStops.

    void IupDrawResetSource(Ihandle* ih);

Resets the current source to **DRAWCOLOR**.

### Path Handles

A path handle stores a path outside the drawing loop. It can be filled, stroked, used as a clipping region, measured or tested against a point.

    Ihandle* IupDrawPathCreate(void);

Creates an empty path. It has no parent and is destroyed with [IupDestroy](iup_destroy.md).

    void IupDrawPathClear(Ihandle* path);

Removes all segments from the path.

The path building functions accept a path handle in place of the canvas, and then add to that path instead of the current path: IupDrawPathMoveTo, IupDrawPathLineTo, IupDrawPathCurveTo, IupDrawPathQuadTo, IupDrawPathArcTo, IupDrawPathClose and the F variants below. IupDrawPathBegin applies to the canvas only, use IupDrawPathClear for a path handle.

    void IupDrawSetPath(Ihandle* ih, Ihandle* path);

Replaces the current path of the canvas with the segments of the path handle. IupDrawPathFill, IupDrawPathStroke and IupDrawSetClipPath then use it, under the transform active when they are called.

    void IupDrawPathGetBounds(Ihandle* path, int* x1, int* y1, int* x2, int* y2);

Returns the bounding rectangle of the path in its own coordinates. Curves contribute their control points and arcs their full ellipse, so the rectangle can be larger than the drawn path. In C, unwanted values can be NULL.

    int IupDrawPathContains(Ihandle* path, int x, int y, int rule);

Returns 1 when the point is inside the path and 0 otherwise. **rule** can be IUP_DRAW_RULE_WINDING or IUP_DRAW_RULE_EVENODD. Open subpaths are closed for the test. The point is in the coordinates of the path, the current transform is not applied. A point on the left or top edge of a shape is inside, one on the right or bottom edge is outside.

    int IupDrawPathSetSvg(Ihandle* path, const char* data);

Replaces the path with SVG path data, as in "M 10 10 L 90 10 Z". The commands M, L, H, V, C, S, Q, T, A and Z are accepted, in upper case for absolute and lower case for relative coordinates. Returns 1 on success, or 0 and leaves the path empty when the data cannot be parsed.

### Floating Point Coordinates

    void IupDrawPathMoveToF(Ihandle* ih, double x, double y);
    void IupDrawPathLineToF(Ihandle* ih, double x, double y);
    void IupDrawPathCurveToF(Ihandle* ih, double x1, double y1, double x2, double y2, double x3, double y3);
    void IupDrawPathQuadToF(Ihandle* ih, double x1, double y1, double x2, double y2);
    void IupDrawPathArcToF(Ihandle* ih, double cx, double cy, double rx, double ry, double a1, double a2);

Same as the functions without the F suffix, with floating point coordinates. A path stores its points in floating point, so the two forms can be mixed. Non-finite coordinates are ignored.

### Text and Images

    void IupDrawText(Ihandle* ih, const char* str, int len, int x, int y, int w, int h);

Draws a text in the given position using the font defined by **DRAWFONT**, if not defined, then use [FONT](../attrib/iup_font.md).
The size of the string is used only in C. Can be -1 so **strlen** is used internally.
The coordinates are relative to the top-left corner of the text.
Strings with multiple lines are accepted using '\n' as line separator.
Horizontal text alignment inside the given box can be controlled using **DRAWTEXTALIGNMENT** attribute: ALEFT (default), ARIGHT and ACENTER options.
The lines of a multiple line text are also aligned against each other.
For single line texts, if the text is larger than its box and **DRAWTEXTWRAP**=YES, then the line will be automatically broken in multiple lines.
The element natural size still uses a single line.
For the remaining lines to be visible, the element should use EXPAND=VERTICAL or set a SIZE/RASTERSIZE with enough height for the wrapped lines.
If the text is larger that its box and **DRAWTEXTELLIPSIS**=YES, an ellipsis ("...") will be placed near the last visible part of the text and replace the invisible part.
It is ignored when DRAWTEXTWRAP=YES.
w and h are optional and can be -1 or 0, then the text size is used and DRAWTEXTWRAP and DRAWTEXTELLIPSIS have no effect.
The text is not automatically clipped to the rectangle, if **DRAWTEXTCLIP**=YES it will be clipped but depending on the driver may affect the clipping set by IupDrawSetClipRect.
The text can be drawn in any angle using **DRAWTEXTORIENTATION**, in degrees and counterclockwise, its layout is not centered inside the given rectangle when text is oriented, to center the layout use **DRAWTEXTLAYOUTCENTER**=YES.
In Motif, only the Xft build draws non-Latin text, the default build is 8 bit.
In Motif, a DRAWFONT that cannot be loaded is replaced by DEFAULTFONT.

    void IupDrawImage(Ihandle* ih, const char* name, int x, int y, int w, int h);

Draws an image given its name. The coordinates are relative to the top-left corner of the image.
The image name follows the same behavior as the IMAGE attribute used by many controls.
Use [IupSetHandle](../func/iup_sethandle.md) or [IupSetAttributeHandle](../func/iup_setattributehandle.md) to associate an image to a name.
See also [IupImage](../elem/iup_image.md).
The **DRAWMAKEINACTIVE** attribute can be used to force the image to be drawn with an inactive state appearance.
The **DRAWBGCOLOR** can be used to control the inactive state background color or when transparency is flattened.
w and h are optional and can be -1 or 0, then the source size will be used, and no zoom will be performed.
For an image with [SCALE](../elem/iup_image.md) the default size is the size the image occupies, as returned by **IupDrawGetImageInfo**.

The **DRAWIMAGESRCRECT** attribute selects a source sub-rectangle in the format "x1 y1 x2 y2" (in image pixels, inclusive). Default: NULL (whole image).

The **DRAWIMAGETINT** attribute is a color "R G B [A]" that replaces the image color keeping its alpha channel, recoloring a monochrome image while preserving its shape. The tint alpha component is multiplied into the image alpha. Default: NULL (no tint).

The **DRAWIMAGEOPACITY** attribute scales the opacity of the drawn image (0-255). Default: 255 (opaque).

The **DRAWIMAGEQUALITY** attribute controls the interpolation used when the image is scaled. Can be: LINEAR or NEAREST. Default: LINEAR.

    void IupDrawBitmap(Ihandle* ih, const unsigned char* data, int width, int height, int stride, int x, int y, int w, int h);

Draws pixels from a buffer owned by the application, without creating an [IupImage](../elem/iup_image.md).
Each pixel is 4 bytes in the order B, G, R and an unused byte; the image is opaque.
width and height are the size of the buffer in pixels, stride is the number of bytes from one line to the next.
The buffer is not kept, it can be changed or released after the call.
w and h are optional and can be -1 or 0, then the source size will be used, and no zoom will be performed.
**DRAWIMAGESRCRECT** selects a source sub-rectangle of the buffer and **DRAWIMAGEQUALITY** the interpolation, as in IupDrawImage;
only the selected part of the buffer is read.

    void IupDrawSelectRect(Ihandle* ih, int x1, int y1, int x2, int y2);

Draws a selection rectangle.

    void IupDrawFocusRect(Ihandle* ih, int x1, int y1, int x2, int y2);

Draws a focus rectangle.

### Information

    void IupDrawGetSize(Ihandle* ih, int *w, int *h);

Returns the drawing area size. In C, unwanted values can be NULL.
Valid only between IupDrawBegin and IupDrawEnd, outside them read the canvas DRAWSIZE attribute.

    void IupDrawGetTextSize(Ihandle* ih, const char* str, int len, int *w, int *h);

Returns the given text size using the font defined by DRAWFONT, if not defined then use [FONT](../attrib/iup_font.md).
In C, unwanted values can be NULL, and if len is -1 the string must be 0 terminated, and len will be calculated using strlen.
In WinUI, the size can differ from the natural size of a control with the same text.

    void IupDrawGetTextMetrics(Ihandle* ih, int *ascent, int *descent, int *line_height);

Returns the font vertical metrics for the font defined by DRAWFONT, if not defined then use [FONT](../attrib/iup_font.md).
**ascent** is the baseline-to-top distance, **descent** the baseline-to-bottom distance, and **line_height** the line spacing. IupDrawText places the baseline at y+ascent. In C, unwanted values can be NULL.

    void IupDrawGetImageInfo(const char* name, int *w, int *h, int *bpp);

Returns the given image size and bits per pixel. bpp can be 8, 24 or 32.
For an image with [SCALE](../elem/iup_image.md) it returns the size the image occupies, not its number of pixels.
In C, unwanted values can be NULL.

    Ihandle* IupDrawGetImage(Ihandle* ih);

Returns the offscreen drawing buffer as an IupImage.
The image has the size of the drawing area, also when [SCREENSCALE](../attrib/iup_globals.md#screenscale-read-only) is above 1.
Must be called between IupDrawBegin and IupDrawEnd.

    char* IupDrawGetSvg(Ihandle* ih);

Returns an SVG string representation of the drawing.
Calls the canvas ACTION callback to draw the SVG, so it must be called outside IupDrawBegin and IupDrawEnd.
The returned string must be freed with `free`.

### Example

    static int canvas_action(Ihandle *ih)
    {
      int w, h;

      IupDrawBegin(ih);

      IupDrawGetSize(ih, &w, &h);

      /* white background */
      IupSetAttribute(ih, "DRAWCOLOR", "255 255 255");
      IupSetAttribute(ih, "DRAWSTYLE", "FILL");
      IupDrawRectangle(ih, 0, 0, w - 1, h - 1);

      /* Guide Lines */
      IupSetAttribute(ih, "DRAWCOLOR", "255 0 0");
      IupSetAttribute(ih, "DRAWSTYLE", "STROKE");
      IupDrawLine(ih, 10, 5, 10, 19);
      IupDrawLine(ih, 14, 5, 14, 19);
      IupDrawLine(ih, 5, 10, 19, 10);
      IupDrawLine(ih, 5, 14, 19, 14);

      /* Stroke Rectangle, must cover guide lines */
      IupSetAttribute(ih, "DRAWCOLOR", "0 0 0");
      IupSetAttribute(ih, "DRAWSTYLE", "STROKE");
      IupDrawRectangle(ih, 10, 10, 14, 14);

      /* Guide Lines */
      IupSetAttribute(ih, "DRAWCOLOR", "255 0 0");
      IupDrawLine(ih, 10, 5 + 30, 10, 19 + 30);
      IupDrawLine(ih, 14, 5 + 30, 14, 19 + 30);
      IupDrawLine(ih, 5, 10 + 30, 19, 10 + 30);
      IupDrawLine(ih, 5, 14 + 30, 19, 14 + 30);

      /* Fill Rectangle, must cover guide lines */
      IupSetAttribute(ih, "DRAWCOLOR", "0 0 0");
      IupSetAttribute(ih, "DRAWSTYLE", "FILL");
      IupDrawRectangle(ih, 10, 10 + 30, 14, 14 + 30);

      IupSetAttribute(ih, "DRAWCOLOR", "255 0 0");
      IupDrawRectangle(ih, 30, 10, 50, 30);

      IupSetAttribute(ih, "DRAWCOLOR", "0 0 0");
      IupDrawArc(ih, 30, 10, 50, 30, 0, 360);

      IupSetAttribute(ih, "DRAWCOLOR", "255 0 0");
      IupDrawRectangle(ih, 60, 10, 80, 30);

      IupSetAttribute(ih, "DRAWCOLOR", "0 0 0");
      IupSetAttribute(ih, "DRAWSTYLE", "FILL");
      IupDrawArc(ih, 60, 10, 80, 30, 0, 360);

      IupSetAttribute(ih, "DRAWCOLOR", "255 0 0");
      IupDrawRectangle(ih, 30, 10 + 30, 50, 30 + 30);

      IupSetAttribute(ih, "DRAWCOLOR", "0 0 0");
      IupDrawArc(ih, 30, 10 + 30, 50, 30 + 30, 45, 135);

      IupSetAttribute(ih, "DRAWCOLOR", "255 0 0");
      IupDrawRectangle(ih, 60, 10 + 30, 80, 30 + 30);

      IupSetAttribute(ih, "DRAWCOLOR", "0 0 0");
      IupSetAttribute(ih, "DRAWSTYLE", "FILL");
      IupDrawArc(ih, 60, 10 + 30, 80, 30 + 30, 45, 135);

      IupSetAttribute(ih, "DRAWCOLOR", "255 0 0");
      IupDrawLine(ih, 20, 70 - 2, 20, 70 + 2);
      IupDrawLine(ih, 20 - 2, 70, 20 + 2, 70);

      IupSetAttribute(ih, "DRAWCOLOR", "0 0 0");
      IupSetAttribute(ih, "DRAWFONT", "Helvetica, -30");
      IupDrawGetTextSize(ih, "Text", -1, &w, &h);
      IupSetAttribute(ih, "DRAWSTYLE", "STROKE");
      IupDrawRectangle(ih, 20, 70, 20 + w, 70 + h);
      IupDrawText(ih, "Text", 0, 20, 70, -1, -1);
      IupSetAttribute(ih, "DRAWTEXTORIENTATION", "0");

      IupSetAttribute(ih, "DRAWSTYLE", "STROKE");
      IupDrawLine(ih, 10, 110, 100, 110);
      IupSetAttribute(ih, "DRAWSTYLE", "STROKE_DASH");
      IupDrawLine(ih, 10, 110 + 5, 100, 110 + 5);
      IupSetAttribute(ih, "DRAWSTYLE", "STROKE_DOT");
      IupDrawLine(ih, 10, 110 + 10, 100, 110 + 10);
      IupSetAttribute(ih, "DRAWSTYLE", "STROKE_DASH_DOT");
      IupDrawLine(ih, 10, 110 + 15, 100, 110 + 15);
      IupSetAttribute(ih, "DRAWSTYLE", "STROKE_DASH_DOT_DOT");
      IupDrawLine(ih, 10, 110 + 20, 100, 110 + 20);

      IupDrawImage(ih, "Test8bpp", 110, 10, -1, -1);
      IupDrawImage(ih, "Test24bpp", 110, 40, -1, -1);
      IupDrawImage(ih, "Test32bpp", 110, 70, -1, -1);

      IupSetAttribute(ih, "DRAWFONT", "Helvetica, Bold -15");
      IupDrawText(ih, IupGetAttribute(ih, "DRAWDRIVER"), -1, 70, 135, -1, -1);

      IupDrawEnd(ih);
      return IUP_DEFAULT;
    }


### See Also

[IupCanvas](../elem/iup_canvas.md), [IupBackgroundBox](../elem/iup_backgroundbox.md), [IupPrintDlg](../dlg/iup_printdlg.md), [IupUpdate](../func/iup_update.md), [IupRedraw](iup_redraw.md)
