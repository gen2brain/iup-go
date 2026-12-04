/** \file
 * \brief Canvas Control for Cocoa
 *
 * See Copyright Notice in "iup.h"
 */


#include <stdio.h>
#include <string.h>
#include <math.h>

#include "iup.h"
#include "iupcbs.h"

#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_drv.h"
#include "iup_canvas.h"
#include "iup_key.h"
#include "iupkey.h"
#include "iup_class.h"
#include "iup_focus.h"

#include "iupcocoa_drv.h"
#include "iupcocoa_draw.h"
#include "iupcocoa_dragdrop.h"


static void cocoaCanvasLayoutUpdateMethod(Ihandle* ih);
static int cocoaCanvasSetDXAttrib(Ihandle* ih, const char* value);
static int cocoaCanvasSetDYAttrib(Ihandle* ih, const char* value);
static void cocoaCanvasComputeNaturalSizeMethod(Ihandle* ih, int* w, int* h, int* expand);

@interface IupCocoaCanvasView : NSControl <NSTextInputClient>

@property(nonatomic, assign) Ihandle* ih;

@property(nonatomic, retain) NSString* textInputMarked;
@property(nonatomic, assign) bool textInputConsumed;

@property(nonatomic, assign, getter=isCurrentKeyWindow) bool currentKeyWindow;
@property(nonatomic, assign, getter=isCurrentFirstResponder) bool currentFirstResponder;

@property(nonatomic, assign) bool startedDrag;
@property(nonatomic, assign) NSPoint dragStartPoint;

@property(nonatomic, assign) CGSize previousSize;

@property(nonatomic, copy) NSColor* backgroundColor;

@property(nonatomic, assign) bool useNativeFocusRing;

- (instancetype) initWithFrame:(NSRect)frame_rect ih:(Ihandle*)ih;

- (void) updateFocus;

@end


@interface IupCocoaFixedView : NSView
@end

@implementation IupCocoaFixedView

- (BOOL) isFlipped
{
  return YES;
}

@end


@interface IupCocoaCanvasContainer : IupCocoaFixedView
@property(nonatomic, assign) BOOL drawsBorder;
@end

@implementation IupCocoaCanvasContainer

- (void) drawRect:(NSRect)dirty_rect
{
  (void)dirty_rect;
  if (!_drawsBorder) return;
  [[NSColor gridColor] set];
  NSFrameRectWithWidth([self bounds], 1.0);
}

@end

IUP_DRV_API void iupcocoaCanvasDrawBuffer(NSBitmapImageRep* buffer, NSRect bounds)
{
  NSGraphicsContext* context = [NSGraphicsContext currentContext];
  [context saveGraphicsState];

  [buffer drawInRect:bounds
            fromRect:NSMakeRect(0, 0, bounds.size.width, bounds.size.height)
           operation:NSCompositingOperationCopy
            fraction:1.0
      respectFlipped:YES
               hints:nil];

  [context restoreGraphicsState];
}

#ifndef GNUSTEP
static int cocoaCanvasGestureState(NSGestureRecognizerState s)
{
  switch (s)
  {
    case NSGestureRecognizerStateBegan:   return IUP_GESTURE_BEGIN;
    case NSGestureRecognizerStateChanged: return IUP_GESTURE_CHANGED;
    case NSGestureRecognizerStateEnded:   return IUP_GESTURE_END;
    default:                              return IUP_GESTURE_CANCEL;
  }
}
#endif /* !GNUSTEP */

#ifndef GNUSTEP
static void cocoaCanvasFireGesture(Ihandle* ih, int gesture, int state, int x, int y, double v1, double v2)
{
  IFniiiidd cb = (IFniiiidd)IupGetCallback(ih, "GESTURE_CB");
  if (cb && cb(ih, gesture, state, x, y, v1, v2) == IUP_CLOSE)
    IupExitLoop();
}
#endif /* !GNUSTEP */

static bool cocoaCanvasLockMotion(Ihandle* ih, NSEvent* ns_event)
{
  IFndds cb;

  if (!ih || !iupAttribGet(ih, "_IUPCOCOA_PGRAB_LOCK"))
    return false;

  cb = (IFndds)IupGetCallback(ih, "RELMOTION_CB");
  if (cb && ([ns_event deltaX] != 0 || [ns_event deltaY] != 0))
  {
    char status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;
    iupcocoaButtonKeySetStatus(ns_event, status);
    if (cb(ih, [ns_event deltaX], [ns_event deltaY], status) == IUP_CLOSE)
      IupExitLoop();
  }
  return true;
}

@implementation IupCocoaCanvasView

- (instancetype) initWithFrame:(NSRect)frame_rect ih:(Ihandle*)ih
{
  self = [super initWithFrame:frame_rect];
  if(self)
  {
    _ih = ih;
    [self setEnabled:YES];

#ifndef GNUSTEP
    /* trackpad gestures; pan is scroll (WHEEL_CB) and tap/long-press are mouse (BUTTON_CB) on the desktop */
    NSMagnificationGestureRecognizer* magnify = [[NSMagnificationGestureRecognizer alloc] initWithTarget:self action:@selector(onMagnify:)];
    [self addGestureRecognizer:magnify];
    [magnify release];

    NSRotationGestureRecognizer* rotate = [[NSRotationGestureRecognizer alloc] initWithTarget:self action:@selector(onRotate:)];
    [self addGestureRecognizer:rotate];
    [rotate release];
#endif /* !GNUSTEP */
  }
  return self;
}

#ifndef GNUSTEP
- (void) onMagnify:(NSMagnificationGestureRecognizer*)g
{
  NSPoint p = [g locationInView:self];
  cocoaCanvasFireGesture(_ih, IUP_GESTURE_PINCH, cocoaCanvasGestureState([g state]), (int)p.x, (int)p.y, 1.0 + (double)[g magnification], 0.0);
}

- (void) onRotate:(NSRotationGestureRecognizer*)g
{
  NSPoint p = [g locationInView:self];
  double deg = (double)[g rotation] * 180.0 / M_PI;
  cocoaCanvasFireGesture(_ih, IUP_GESTURE_ROTATE, cocoaCanvasGestureState([g state]), (int)p.x, (int)p.y, deg, 0.0);
}

- (void) swipeWithEvent:(NSEvent*)the_event
{
  if (!_ih || !IupGetCallback(_ih, "GESTURE_CB"))
  {
    [super swipeWithEvent:the_event];
    return;
  }
  NSPoint p = [self convertPoint:[the_event locationInWindow] fromView:nil];
  CGFloat dx = [the_event deltaX];
  CGFloat dy = [the_event deltaY];
  int dir;
  /* AppKit swipe: +deltaX = left, +deltaY = up */
  if (fabs(dx) > fabs(dy)) dir = dx > 0 ? IUP_GESTURE_SWIPE_LEFT : IUP_GESTURE_SWIPE_RIGHT;
  else                     dir = dy > 0 ? IUP_GESTURE_SWIPE_UP : IUP_GESTURE_SWIPE_DOWN;
  cocoaCanvasFireGesture(_ih, IUP_GESTURE_SWIPE, IUP_GESTURE_END, (int)p.x, (int)p.y, (double)dir, 0.0);
}
#endif /* !GNUSTEP */

- (void) dealloc
{
  NSNotificationCenter* notification_center = [NSNotificationCenter defaultCenter];
  [notification_center removeObserver:self];
  [self setBackgroundColor:nil];
  [self setTextInputMarked:nil];

  [super dealloc];
}

- (BOOL) isFlipped
{
  if (iupAttribGet(_ih, "_IUP_GLCONTROLDATA"))
    return NO;
  return YES;
}

- (BOOL) isOpaque
{
  if (iupAttribGet(_ih, "_IUP_GLCONTROLDATA"))
    return YES;
  return NO;
}

- (void) viewWillMoveToWindow:(NSWindow*)newWindow
{
  [super viewWillMoveToWindow:newWindow];

  NSNotificationCenter* notification_center = [NSNotificationCenter defaultCenter];
  if([self window])
  {
    [notification_center removeObserver:self name:NSWindowDidBecomeKeyNotification object:[self window]];
    [notification_center removeObserver:self name:NSWindowDidResignKeyNotification object:[self window]];
  }
}

- (void) viewDidMoveToWindow
{
  [super viewDidMoveToWindow];

  NSNotificationCenter* notification_center = [NSNotificationCenter defaultCenter];
  if([self window])
  {
    [notification_center addObserver:self
                            selector:@selector(windowDidBecomeKeyNotification:)
                                name:NSWindowDidBecomeKeyNotification
                              object:[self window]
    ];
    [notification_center addObserver:self
                            selector:@selector(windowDidResignKeyNotification:)
                                name:NSWindowDidResignKeyNotification
                              object:[self window]
    ];

    /* updateTrackingAreas is not called until the frame changes */
    [self updateTrackingAreas];

#ifdef GNUSTEP
    /* GNUstep forwards NSMouseMoved only when the window asks for it, a tracking area is not enough */
    [[self window] setAcceptsMouseMovedEvents:YES];
#endif
  }
}

- (void) drawRect:(NSRect)dirty_rect
{
  NSRect bounds = [self bounds];

  if (iupAttribGet(_ih, "_IUP_GLCONTROLDATA"))
  {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    NSOpenGLContext* gl_context = (NSOpenGLContext*)iupAttribGet(_ih, "CONTEXT");
    if (gl_context)
    {
      [gl_context clearDrawable];
      [gl_context setView:self];
      [gl_context update];
    }
#pragma clang diagnostic pop

    IFn cb = (IFn)IupGetCallback(_ih, "ACTION");
    if (cb && !(_ih->data->inside_resize))
    {
      iupAttribSetStrf(_ih, "CLIPRECT", "%.0f %.0f %.0f %.0f",
                       dirty_rect.origin.x, dirty_rect.origin.y,
                       dirty_rect.origin.x + dirty_rect.size.width - 1,
                       dirty_rect.origin.y + dirty_rect.size.height - 1);
      cb(_ih);
      iupAttribSet(_ih, "CLIPRECT", NULL);
    }
    return;
  }

  if (bounds.size.width <= 0 || bounds.size.height <= 0)
    return;

  if (iupAttribGet(_ih, "_IUPCOCOA_BUFFER_PENDING"))
  {
    NSBitmapImageRep* buffer = (NSBitmapImageRep*)iupAttribGet(_ih, "_IUPCOCOA_CANVAS_BUFFER");

    if (buffer)
    {
      if ((NSInteger)[buffer size].width == (NSInteger)bounds.size.width &&
          (NSInteger)[buffer size].height == (NSInteger)bounds.size.height)
      {
        iupcocoaCanvasDrawBuffer(buffer, bounds);
        iupAttribSet(_ih, "_IUPCOCOA_BUFFER_PENDING", NULL);
        return;
      }
    }
  }

  IFn call_back = (IFn)IupGetCallback(_ih, "ACTION");

  if (call_back)
  {
    NSRect clip_rect = NSIntersectionRect(dirty_rect, bounds);

    if (clip_rect.size.width <= 0 || clip_rect.size.height <= 0)
    {
      iupAttribSet(_ih, "CLIPRECT", NULL);
    }
    else
    {
      double x1 = floor(clip_rect.origin.x);
      double y1 = floor(clip_rect.origin.y);
      double x2 = ceil(clip_rect.origin.x + clip_rect.size.width) - 1;
      double y2 = ceil(clip_rect.origin.y + clip_rect.size.height) - 1;

      if (x2 < x1) x2 = x1;
      if (y2 < y1) y2 = y1;

      iupAttribSetStrf(_ih, "CLIPRECT", "%.0f %.0f %.0f %.0f", x1, y1, x2, y2);
    }

    CGContextRef cgContext = [[NSGraphicsContext currentContext] CGContext];
    iupAttribSet(_ih, "CGCONTEXT", (char*)cgContext);

    call_back(_ih);

    iupAttribSet(_ih, "CGCONTEXT", NULL);
    iupAttribSet(_ih, "CLIPRECT", NULL);

    {
      NSBitmapImageRep* buffer = (NSBitmapImageRep*)iupAttribGet(_ih, "_IUPCOCOA_CANVAS_BUFFER");
      if (buffer)
        iupcocoaCanvasDrawBuffer(buffer, bounds);
    }
  }
  else
  {
    if ([self backgroundColor])
    {
      NSRect fill_rect = NSIntersectionRect(dirty_rect, [self bounds]);
      if (!NSIsEmptyRect(fill_rect))
      {
        [[self backgroundColor] set];
        NSRectFill(fill_rect);
      }
    }
  }
}

- (void) frameDidChangeNotification:(NSNotification*)the_notification
{
  NSRect view_rect = NSZeroRect;
  id notification_object = [the_notification object];

  if (![notification_object isKindOfClass:[NSView class]])
  {
    return;
  }
  view_rect = [(NSView*)notification_object frame];

  CGSize previous_size = [self previousSize];

  if(CGSizeEqualToSize(previous_size, view_rect.size))
  {
    return;
  }

  [self setPreviousSize:view_rect.size];

  if (iupAttribGet(_ih, "_IUP_GLCONTROLDATA") && !iupAttribGet(_ih, "_IUPCOCOA_GL_VIEW_ATTACHED"))
  {
    if (view_rect.size.width > 0 && view_rect.size.height > 0)
    {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
      NSOpenGLContext* gl_context = (NSOpenGLContext*)iupAttribGet(_ih, "CONTEXT");
      if (gl_context)
      {
        if ([NSThread isMainThread])
          [gl_context setView:self];
        else
          dispatch_sync(dispatch_get_main_queue(), ^{ [gl_context setView:self]; });
        iupAttribSet(_ih, "_IUPCOCOA_GL_VIEW_ATTACHED", "1");
      }
#pragma clang diagnostic pop
    }
  }

  IFnii call_back = (IFnii)IupGetCallback(_ih, "RESIZE_CB");
  if(call_back && !_ih->data->inside_resize)
  {
    _ih->data->inside_resize = 1;

    int width, height;
    if (iupAttribGet(_ih, "_IUP_GLCONTROLDATA"))
    {
      NSRect backing_bounds = [self convertRectToBacking:[self bounds]];
      width = iupROUND(backing_bounds.size.width);
      height = iupROUND(backing_bounds.size.height);
    }
    else
    {
      width = iupROUND(view_rect.size.width);
      height = iupROUND(view_rect.size.height);
    }

    call_back(_ih, width, height);

    _ih->data->inside_resize = 0;
  }
}

- (void) globalFrameDidChangeNotification:(NSNotification*)the_notification
{
  if (_ih && iupAttribGet(_ih, "_IUP_GLCONTROLDATA"))
  {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    NSOpenGLContext* gl_context = (NSOpenGLContext*)iupAttribGet(_ih, "CONTEXT");
    if (gl_context)
    {
      [gl_context makeCurrentContext];
      [gl_context update];
    }
#pragma clang diagnostic pop
  }
}

- (void) windowDidBecomeKeyNotification:(NSNotification*)the_notification
{
  [self setCurrentKeyWindow:true];
  [self updateFocus];
}

- (void) windowDidResignKeyNotification:(NSNotification*)the_notification
{
  [self setCurrentKeyWindow:false];
  [self updateFocus];
}

- (BOOL) acceptsFirstResponder
{
  return [self isEnabled];
}

- (BOOL) needsPanelToBecomeKey
{
  return YES;
}

- (BOOL) canBecomeKeyView
{
  return [self isEnabled];
}

- (BOOL) becomeFirstResponder
{
  if (![self isEnabled])
  {
    [self setCurrentFirstResponder:false];
    [self updateFocus];
    return NO;
  }

  BOOL accepted = [super becomeFirstResponder];
  if(accepted)
  {
    [self setCurrentFirstResponder:true];
    [self updateFocus];
  }
  return accepted;
}

- (BOOL) resignFirstResponder
{
  BOOL ret_val = [super resignFirstResponder];
  if(ret_val)
  {
    [self setCurrentFirstResponder:false];
    [self updateFocus];
  }
  return ret_val;
}

- (void) drawFocusRingMask
{
  if([self useNativeFocusRing])
  {
    NSRectFill([self bounds]);
  }
  else
  {
    NSRectFill(NSZeroRect);
  }
}

- (NSRect) focusRingMaskBounds
{
  if([self useNativeFocusRing])
  {
    return [self bounds];
  }
  return NSZeroRect;
}

- (void) updateFocus
{
  if([self isCurrentFirstResponder] && [[self window] isKeyWindow])
  {
    iupcocoaFocusIn(_ih);
  }
  else
  {
    iupCallKillFocusCb(_ih);
  }
  [self setNeedsDisplay:YES];
}

- (BOOL) acceptsFirstMouse:(NSEvent*)theEvent
{
  return YES;
}

- (void) updateTrackingAreas
{
  [super updateTrackingAreas];

  for (NSTrackingArea* area in [self trackingAreas])
  {
    if ([area owner] == self)
    {
      [self removeTrackingArea:area];
    }
  }

  NSTrackingAreaOptions options = NSTrackingMouseEnteredAndExited |
                                  NSTrackingMouseMoved |
                                  NSTrackingActiveInKeyWindow |
                                  NSTrackingInVisibleRect;
  NSTrackingArea* tracking_area = [[NSTrackingArea alloc] initWithRect:[self bounds]
                                                               options:options
                                                                 owner:self
                                                              userInfo:nil];
  [self addTrackingArea:tracking_area];
  [tracking_area release];
}

- (void) mouseEntered:(NSEvent*)the_event
{
  if (![self isEnabled]) return;

  IFn cb = (IFn)IupGetCallback(_ih, "ENTERWINDOW_CB");
  if (cb)
  {
    if (cb(_ih) == IUP_CLOSE)
      IupExitLoop();
  }
}

- (void) mouseExited:(NSEvent*)the_event
{
  if (![self isEnabled]) return;

  IFn cb = (IFn)IupGetCallback(_ih, "LEAVEWINDOW_CB");
  if (cb)
  {
    if (cb(_ih) == IUP_CLOSE)
      IupExitLoop();
  }
}

- (void) flagsChanged:(NSEvent*)the_event
{
  if(![self isEnabled]) return;

  unsigned short mac_key_code = [the_event keyCode];
  if(!iupcocoaModifierEvent(_ih, the_event, (int)mac_key_code))
  {
    [super flagsChanged:the_event];
  }
}

/* Option composes a character, which is right for text but hides Meta from a terminal */
static BOOL cocoaCanvasOptionIsMeta(Ihandle* ih, NSEvent* the_event)
{
  NSEventModifierFlags flags;

  if (!iupAttribGetBoolean(ih, "OPTIONASMETA"))
    return NO;

  flags = [the_event modifierFlags];
  return (flags & NSEventModifierFlagOption) && !(flags & NSEventModifierFlagCommand);
}

- (void) keyDown:(NSEvent*)the_event
{
  if(![self isEnabled]) return;

  if (IupGetCallback(_ih, "TEXTINPUT_CB") && !cocoaCanvasOptionIsMeta(_ih, the_event) &&
      !iup_isKeyPadXkey(iupcocoaKeyDecodeEvent(the_event, (int)[the_event keyCode])))
  {
    [self setTextInputConsumed:false];
#ifdef GNUSTEP
    /* the input manager never calls back into insertText:, so feed it the characters directly */
    [self insertText:[the_event characters] replacementRange:NSMakeRange(NSNotFound, 0)];
#else
    [[self inputContext] handleEvent:the_event];
#endif
    if ([self textInputConsumed])
      return;
    if ([self hasMarkedText])
      return;
  }

  unsigned short mac_key_code = [the_event keyCode];
  if(!iupcocoaKeyEvent(_ih, the_event, (int)mac_key_code, true))
  {
    [super keyDown:the_event];
  }
}

- (void) insertText:(id)a_string replacementRange:(NSRange)replacement_range
{
  NSString* text = [a_string isKindOfClass:[NSAttributedString class]] ? [a_string string] : a_string;
  (void)replacement_range;
  [self setTextInputMarked:nil];
  if ([text length] == 0)
    return;
  if ([text length] == 1 && ([text characterAtIndex:0] < 0x20 || [text characterAtIndex:0] == 0x7F))
    return;
  if (iupKeyCallTextInputCb(_ih, [text UTF8String]) == IUP_IGNORE)
    [self setTextInputConsumed:true];
}

- (void) doCommandBySelector:(SEL)a_selector
{
  (void)a_selector;
}

- (void) setMarkedText:(id)a_string selectedRange:(NSRange)selected_range replacementRange:(NSRange)replacement_range
{
  NSString* text = [a_string isKindOfClass:[NSAttributedString class]] ? [a_string string] : a_string;
  (void)selected_range;
  (void)replacement_range;
  [self setTextInputMarked:([text length] > 0) ? text : nil];
}

- (void) unmarkText
{
  [self setTextInputMarked:nil];
}

- (BOOL) hasMarkedText
{
  return [self textInputMarked] != nil;
}

- (NSRange) markedRange
{
  NSString* marked = [self textInputMarked];
  if (marked)
    return NSMakeRange(0, [marked length]);
  return NSMakeRange(NSNotFound, 0);
}

- (NSRange) selectedRange
{
  return NSMakeRange(0, 0);
}

- (NSArray<NSAttributedStringKey>*) validAttributesForMarkedText
{
  return [NSArray array];
}

- (NSAttributedString*) attributedSubstringForProposedRange:(NSRange)a_range actualRange:(NSRangePointer)actual_range
{
  (void)a_range;
  (void)actual_range;
  return nil;
}

- (NSRect) firstRectForCharacterRange:(NSRange)a_range actualRange:(NSRangePointer)actual_range
{
  NSRect rect = [self convertRect:[self bounds] toView:nil];
  (void)a_range;
  (void)actual_range;
  return [[self window] convertRectToScreen:rect];
}

- (NSUInteger) characterIndexForPoint:(NSPoint)a_point
{
  (void)a_point;
  return 0;
}

- (void) keyUp:(NSEvent*)the_event
{
  if(![self isEnabled]) return;

  unsigned short mac_key_code = [the_event keyCode];
  if(!iupcocoaKeyEvent(_ih, the_event, (int)mac_key_code, false))
  {
    [super keyUp:the_event];
  }
}

- (void) mouseDown:(NSEvent*)the_event
{
  if(![self isEnabled]) return;

  if([cocoaSourceDragGetAssociatedData(_ih) isDragSourceEnabled])
  {
    NSPoint point = [self convertPoint:[the_event locationInWindow] fromView:nil];
    if(![self isFlipped])
      point.y = [self bounds].size.height - point.y;
    [self setDragStartPoint:point];
    [self setStartedDrag:false];
  }

  iupcocoaCommonBaseHandleMouseButtonCallback(_ih, the_event, self, true);
}

- (void) mouseMoved:(NSEvent*)the_event
{
  if(![self isEnabled]) return;
  if (cocoaCanvasLockMotion(_ih, the_event)) return;

  if(!iupcocoaCommonBaseHandleMouseMotionCallback(_ih, the_event, self))
  {
    [super mouseMoved:the_event];
  }
}

- (void) mouseDragged:(NSEvent*)the_event
{
  if(![self isEnabled]) return;
  if (cocoaCanvasLockMotion(_ih, the_event)) return;

  if(!iupcocoaCommonBaseHandleMouseMotionCallback(_ih, the_event, self))
  {
    [super mouseDragged:the_event];
  }

  /* start the drag past the threshold (no built-in drag on a custom view) */
  if(![self startedDrag] && [cocoaSourceDragGetAssociatedData(_ih) isDragSourceEnabled])
  {
    NSPoint point = [self convertPoint:[the_event locationInWindow] fromView:nil];
    if(![self isFlipped])
      point.y = [self bounds].size.height - point.y;

    CGFloat dx = point.x - [self dragStartPoint].x;
    CGFloat dy = point.y - [self dragStartPoint].y;
    if(dx*dx + dy*dy >= 25)
    {
      [self setStartedDrag:true];
      IupSetStrf(_ih, "DRAGSTART", "%d,%d", (int)[self dragStartPoint].x, (int)[self dragStartPoint].y);
    }
  }
}

- (void) mouseUp:(NSEvent*)the_event
{
  [self setStartedDrag:false];
  if(![self isEnabled]) return;

  if(!iupcocoaCommonBaseHandleMouseButtonCallback(_ih, the_event, self, false))
  {
    [super mouseUp:the_event];
  }
}

- (void) rightMouseDown:(NSEvent*)the_event
{
  if(![self isEnabled]) return;

  iupcocoaCommonBaseHandleMouseButtonCallback(_ih, the_event, self, true);
}

- (void) rightMouseDragged:(NSEvent*)the_event
{
  if(![self isEnabled]) return;
  if (cocoaCanvasLockMotion(_ih, the_event)) return;

  if(!iupcocoaCommonBaseHandleMouseMotionCallback(_ih, the_event, self))
  {
    [super rightMouseDragged:the_event];
  }
}

- (void) rightMouseUp:(NSEvent*)the_event
{
  if(![self isEnabled]) return;

  if(!iupcocoaCommonBaseHandleMouseButtonCallback(_ih, the_event, self, false))
  {
    [super rightMouseUp:the_event];
  }
}

- (void) otherMouseDown:(NSEvent*)the_event
{
  if(![self isEnabled]) return;

  iupcocoaCommonBaseHandleMouseButtonCallback(_ih, the_event, self, true);
}

- (void) otherMouseDragged:(NSEvent*)the_event
{
  if(![self isEnabled]) return;
  if (cocoaCanvasLockMotion(_ih, the_event)) return;

  if(!iupcocoaCommonBaseHandleMouseMotionCallback(_ih, the_event, self))
  {
    [super otherMouseDragged:the_event];
  }
}

- (void) otherMouseUp:(NSEvent*)the_event
{
  if(![self isEnabled]) return;

  if(!iupcocoaCommonBaseHandleMouseButtonCallback(_ih, the_event, self, false))
  {
    [super otherMouseUp:the_event];
  }
}

- (void) _updateIupScrollState
{
  if (!_ih) return;

  double old_posx = _ih->data->posx;
  double old_posy = _ih->data->posy;

  double xmin = iupAttribGetDouble(_ih, "XMIN");
  double xmax = iupAttribGetDouble(_ih, "XMAX");
  double dx = iupAttribGetDouble(_ih, "DX");

  double ymin = iupAttribGetDouble(_ih, "YMIN");
  double ymax = iupAttribGetDouble(_ih, "YMAX");
  double dy = iupAttribGetDouble(_ih, "DY");

  double content_width = xmax - xmin;
  double content_height = ymax - ymin;

  double new_posx = old_posx;
  double new_posy = old_posy;

  if (_ih->data->sb & IUP_SB_HORIZ)
  {
    NSScroller* h_scroller = (NSScroller*)iupAttribGet(_ih, "_IUPCOCOA_CANVAS_SBHORIZ");
    if (h_scroller && content_width > dx)
    {
      CGFloat double_value = [h_scroller doubleValue];
      double scrollable_range = content_width - dx;
      new_posx = xmin + (double_value * scrollable_range);

      double max_posx = xmax - dx;
      if (max_posx < xmin) max_posx = xmin;
      if (new_posx < xmin) new_posx = xmin;
      if (new_posx > max_posx) new_posx = max_posx;
    }
  }

  if (_ih->data->sb & IUP_SB_VERT)
  {
    NSScroller* v_scroller = (NSScroller*)iupAttribGet(_ih, "_IUPCOCOA_CANVAS_SBVERT");
    if (v_scroller && content_height > dy)
    {
      CGFloat double_value = [v_scroller doubleValue];
      double scrollable_range = content_height - dy;
      new_posy = ymin + (double_value * scrollable_range);

      double max_posy = ymax - dy;
      if (max_posy < ymin) max_posy = ymin;
      if (new_posy < ymin) new_posy = ymin;
      if (new_posy > max_posy) new_posy = max_posy;
    }
  }

  double delta_x = new_posx - old_posx;
  double delta_y = new_posy - old_posy;

  if (fabs(delta_x) < 1e-6 && fabs(delta_y) < 1e-6)
  {
    return;
  }

  _ih->data->posx = new_posx;
  _ih->data->posy = new_posy;

  IFniff scroll_cb = (IFniff)IupGetCallback(_ih, "SCROLL_CB");
  if (scroll_cb)
  {
    int op = (fabs(delta_y) >= fabs(delta_x)) ? IUP_SBPOSV : IUP_SBPOSH;
    scroll_cb(_ih, op, (float)_ih->data->posx, (float)_ih->data->posy);
  }
  else
  {
    IFn action_cb = (IFn)IupGetCallback(_ih, "ACTION");
    if (action_cb)
    {
      iupdrvRedrawNow(_ih);
    }
  }
}

- (void) scrollWheel:(NSEvent*)the_event
{
  if (![self isEnabled])
  {
    [super scrollWheel:the_event];
    return;
  }

  if (iupAttribGetBoolean(_ih, "WHEELDROPFOCUS"))
  {
    Ihandle* ih_focus = IupGetFocus();
    if (iupObjectCheck(ih_focus))
      iupAttribSetClassObject(ih_focus, "SHOWDROPDOWN", "NO");
  }

  CGFloat deltaY = [the_event deltaY];
  CGFloat deltaX = [the_event deltaX];
  BOOL handled = NO;

  if (fabs(deltaY) > 0.0)
    handled = [self _wheelAxis:NO delta:deltaY event:the_event];
#ifdef GNUSTEP
  deltaX = -deltaX;
#endif
  if (fabs(deltaX) > 0.0 && iupObjectCheck(_ih))
    handled = [self _wheelAxis:YES delta:deltaX event:the_event] || handled;

  if (!handled)
    [super scrollWheel:the_event];
}

- (BOOL) _wheelAxis:(BOOL)horizontal delta:(CGFloat)delta event:(NSEvent*)the_event
{
  const char* name = horizontal ? "HWHEEL_CB" : "WHEEL_CB";
  if (IupGetCallback(_ih, name))
  {
    iupcocoaCommonBaseScrollWheelCallback(_ih, the_event, self, name, delta);
    return YES;
  }

  double step = iupAttribGetDouble(_ih, horizontal ? "DX" : "DY");
  if (step <= 0.0)
    return NO;

  int op;
  if (horizontal)
  {
    IupSetDouble(_ih, "POSX", _ih->data->posx - delta * step / 10.0);
    op = (delta > 0) ? IUP_SBLEFT : IUP_SBRIGHT;
  }
  else
  {
    IupSetDouble(_ih, "POSY", _ih->data->posy - delta * step / 10.0);
    op = (delta > 0) ? IUP_SBUP : IUP_SBDN;
  }

  IFniff scroll_cb = (IFniff)IupGetCallback(_ih, "SCROLL_CB");
  if (scroll_cb)
    scroll_cb(_ih, op, (float)_ih->data->posx, (float)_ih->data->posy);
  else if (IupGetCallback(_ih, "ACTION"))
    iupdrvRedrawNow(_ih);
  return YES;
}

- (NSDragOperation) draggingEntered:(id<NSDraggingInfo>)the_sender
{
  IupTargetDropAssociatedData* target_drop_data = cocoaTargetDropGetAssociatedData(_ih);
  NSArray* supported_types = [target_drop_data dropRegisteredTypes];
  NSPasteboard* paste_board = [the_sender draggingPasteboard];

  if([paste_board availableTypeFromArray:supported_types])
  {
    IFniis call_back = (IFniis)IupGetCallback(_ih, "DROPMOTION_CB");
    if(call_back)
    {
      NSPoint window_point = [the_sender draggingLocation];
      NSPoint view_point = [self convertPoint:window_point fromView:nil];

      char mod_status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;
      call_back(_ih, (int)view_point.x, (int)view_point.y, mod_status);
    }

    return iupAttribGetBoolean(_ih, "DRAGSOURCEMOVE") ? NSDragOperationMove : NSDragOperationCopy;
  }
  return NSDragOperationNone;
}

- (BOOL) performDragOperation:(id<NSDraggingInfo>)the_sender
{
  NSPasteboard* paste_board = [the_sender draggingPasteboard];
  NSPoint drop_point = [self convertPoint:[the_sender draggingLocation] fromView:nil];

  cocoaTargetDropBasePerformDropCallback(_ih, the_sender, paste_board, drop_point);
  return YES;
}

- (void) scrollerAction:(id)sender
{
  if (![sender isKindOfClass:[NSScroller class]]) return;

  NSScroller* scroller = (NSScroller*)sender;
  int is_vert = (scroller == (NSScroller*)iupAttribGet(_ih, "_IUPCOCOA_CANVAS_SBVERT"));
  double page = iupAttribGetDouble(_ih, is_vert ? "DY" : "DX");
#ifdef GNUSTEP
  double line = page / 10;
  if (iupAttribGet(_ih, is_vert ? "LINEY" : "LINEX"))
    line = iupAttribGetDouble(_ih, is_vert ? "LINEY" : "LINEX");
  if (line == 0) line = 1;
#endif

  double step;
  int op;
  switch ([scroller hitPart])
  {
    case NSScrollerDecrementPage: step = -page; op = is_vert ? IUP_SBPGUP : IUP_SBPGLEFT; break;
    case NSScrollerIncrementPage: step = page;  op = is_vert ? IUP_SBPGDN : IUP_SBPGRIGHT; break;
#ifdef GNUSTEP
    case NSScrollerDecrementLine: step = -line; op = is_vert ? IUP_SBUP : IUP_SBLEFT; break;
    case NSScrollerIncrementLine: step = line;  op = is_vert ? IUP_SBDN : IUP_SBRIGHT; break;
#endif
    default:
      [self _updateIupScrollState];
      return;
  }

  double old_pos = is_vert ? _ih->data->posy : _ih->data->posx;
  IupSetDouble(_ih, is_vert ? "POSY" : "POSX", old_pos + step);
  double new_pos = is_vert ? _ih->data->posy : _ih->data->posx;
  if (new_pos == old_pos) return;

  IFniff scroll_cb = (IFniff)IupGetCallback(_ih, "SCROLL_CB");
  if (scroll_cb)
    scroll_cb(_ih, op, (float)_ih->data->posx, (float)_ih->data->posy);
  else if (IupGetCallback(_ih, "ACTION"))
    iupdrvRedrawNow(_ih);
}

@end


static NSScroller* cocoaCanvasGetScroller(Ihandle* ih, int vert)
{
  return (NSScroller*)iupAttribGet(ih, vert ? "_IUPCOCOA_CANVAS_SBVERT" : "_IUPCOCOA_CANVAS_SBHORIZ");
}

static IupCocoaCanvasView* cocoaCanvasGetCanvasView(Ihandle* ih)
{
  IupCocoaCanvasView* canvas_view = (IupCocoaCanvasView*)iupAttribGet(ih, "_IUPCOCOA_CANVAS_VIEW");
  NSCAssert([canvas_view isKindOfClass:[IupCocoaCanvasView class]], @"Expected IupCocoaCanvasView");
  return canvas_view;
}

static void cocoaCanvasUpdateChildLayout(Ihandle* ih)
{
  IupCocoaCanvasView* canvas_view = cocoaCanvasGetCanvasView(ih);
  NSScroller* sb_horiz = cocoaCanvasGetScroller(ih, 0);
  NSScroller* sb_vert = cocoaCanvasGetScroller(ih, 1);
  int width = ih->currentwidth;
  int height = ih->currentheight;
  int border = iupAttribGetInt(ih, "_IUPCOCOA_CANVAS_BORDER");
  int sb_vert_width = 0, sb_horiz_height = 0;
  if (width <= 0 || height <= 0) return;

  if (sb_vert && ![sb_vert isHidden])
    sb_vert_width = iupdrvGetScrollbarSize();
  if (sb_horiz && ![sb_horiz isHidden])
    sb_horiz_height = iupdrvGetScrollbarSize();

  if (sb_vert_width)
    [sb_vert setFrame:NSMakeRect(width - sb_vert_width - border, border, sb_vert_width, height - sb_horiz_height - 2 * border)];
  if (sb_horiz_height)
    [sb_horiz setFrame:NSMakeRect(border, height - sb_horiz_height - border, width - sb_vert_width - 2 * border, sb_horiz_height)];

  [canvas_view setFrame:NSMakeRect(border, border, width - sb_vert_width - 2 * border, height - sb_horiz_height - 2 * border)];
}

static int cocoaCanvasSetBgColorAttrib(Ihandle* ih, const char* value)
{
  IupCocoaCanvasView* canvas_view = cocoaCanvasGetCanvasView(ih);
  unsigned char r, g, b;
  if (iupStrToRGB(value, &r, &g, &b))
  {
    NSColor* the_color = [NSColor colorWithSRGBRed:(CGFloat)r/255.0 green:(CGFloat)g/255.0 blue:(CGFloat)b/255.0 alpha:1.0];
    [canvas_view setBackgroundColor:the_color];
    [canvas_view setNeedsDisplay:YES];
  }
  return 1;
}

static int cocoaCanvasSetUpdateRectAttrib(Ihandle* ih, const char* value)
{
  int x1, y1, x2, y2;
  if (value && !iupAttribGet(ih, "_IUP_GLCONTROLDATA") && iupStrToRect(value, &x1, &y1, &x2, &y2))
  {
    IupCocoaCanvasView* canvas_view = cocoaCanvasGetCanvasView(ih);
    [canvas_view setNeedsDisplayInRect:NSMakeRect(x1, y1, x2 - x1 + 1, y2 - y1 + 1)];
  }
  else
    iupdrvPostRedraw(ih);
  return 0;
}

static int cocoaCanvasSetDXAttrib(Ihandle* ih, const char* value)
{
  if (ih->data->sb & IUP_SB_HORIZ)
  {
    NSScroller* scroller = cocoaCanvasGetScroller(ih, 0);
    if (!scroller) return 0;

    double dx;
    if (value) iupStrToDouble(value, &dx);
    else dx = iupAttribGetDouble(ih, "DX");

    double xmin = iupAttribGetDouble(ih, "XMIN");
    double xmax = iupAttribGetDouble(ih, "XMAX");
    double content_width = xmax - xmin;

    if (dx >= content_width)
    {
      if (iupAttribGetBoolean(ih, "XAUTOHIDE"))
      {
        [scroller setHidden:YES];
        iupAttribSet(ih, "SB_RESIZE", "YES");
      }
      else
      {
        [scroller setHidden:NO];
        [scroller setEnabled:NO];
      }
      iupAttribSet(ih, "XHIDDEN", "YES");
      if (ih->data->posx != xmin) IupSetDouble(ih, "POSX", xmin);
    }
    else
    {
      [scroller setHidden:NO];
      [scroller setEnabled:YES];
      iupAttribSet(ih, "SB_RESIZE", "YES");
      iupAttribSet(ih, "XHIDDEN", "NO");

      if (content_width > 0)
        [scroller setKnobProportion:(CGFloat)(dx / content_width)];
    }
    cocoaCanvasUpdateChildLayout(ih);
    [scroller setNeedsDisplay:YES];
  }
  return 1;
}

static int cocoaCanvasSetDYAttrib(Ihandle* ih, const char* value)
{
  if (ih->data->sb & IUP_SB_VERT)
  {
    NSScroller* scroller = cocoaCanvasGetScroller(ih, 1);
    if (!scroller) return 0;

    double dy;
    if (value) iupStrToDouble(value, &dy);
    else dy = iupAttribGetDouble(ih, "DY");

    double ymin = iupAttribGetDouble(ih, "YMIN");
    double ymax = iupAttribGetDouble(ih, "YMAX");
    double content_height = ymax - ymin;

    if (dy >= content_height)
    {
      if (iupAttribGetBoolean(ih, "YAUTOHIDE"))
      {
        [scroller setHidden:YES];
        iupAttribSet(ih, "SB_RESIZE", "YES");
      }
      else
      {
        [scroller setHidden:NO];
        [scroller setEnabled:NO];
      }
      iupAttribSet(ih, "YHIDDEN", "YES");
      if (ih->data->posy != ymin) IupSetDouble(ih, "POSY", ymin);
    }
    else
    {
      [scroller setHidden:NO];
      [scroller setEnabled:YES];
      iupAttribSet(ih, "SB_RESIZE", "YES");
      iupAttribSet(ih, "YHIDDEN", "NO");

      if (content_height > 0)
        [scroller setKnobProportion:(CGFloat)(dy / content_height)];
    }
    cocoaCanvasUpdateChildLayout(ih);
    [scroller setNeedsDisplay:YES];
  }
  return 1;
}

static int cocoaCanvasSetPosXAttrib(Ihandle* ih, const char* value)
{
  if (!(ih->data->sb & IUP_SB_HORIZ)) return 1;

  NSScroller* scroller = cocoaCanvasGetScroller(ih, 0);
  if (!scroller) return 0;

  double posx;
  if (!iupStrToDouble(value, &posx)) return 1;

  double xmin = iupAttribGetDouble(ih, "XMIN");
  double xmax = iupAttribGetDouble(ih, "XMAX");
  double dx = iupAttribGetDouble(ih, "DX");

  double content_width = xmax - xmin;
  double max_posx = xmax - dx;

  if (dx >= content_width)
  {
    posx = xmin;
  }

  if (posx < xmin) posx = xmin;
  if (posx > max_posx)
  {
    if (max_posx < xmin) max_posx = xmin;
    posx = max_posx;
  }

  ih->data->posx = posx;

  if (content_width > dx && dx > 0)
  {
    double scrollable_range = content_width - dx;
    CGFloat double_value = (CGFloat)((posx - xmin) / scrollable_range);

    if (double_value < 0.0) double_value = 0.0;
    if (double_value > 1.0) double_value = 1.0;

    [scroller setDoubleValue:double_value];

    IupCocoaCanvasView* canvas_view = cocoaCanvasGetCanvasView(ih);
    [canvas_view setNeedsDisplay:YES];
  }

  return 1;
}

static int cocoaCanvasSetPosYAttrib(Ihandle* ih, const char* value)
{
  if (!(ih->data->sb & IUP_SB_VERT)) return 1;

  NSScroller* scroller = cocoaCanvasGetScroller(ih, 1);
  if (!scroller) return 0;

  double posy;
  if (!iupStrToDouble(value, &posy)) return 1;

  double ymin = iupAttribGetDouble(ih, "YMIN");
  double ymax = iupAttribGetDouble(ih, "YMAX");
  double dy = iupAttribGetDouble(ih, "DY");

  double content_height = ymax - ymin;
  double max_posy = ymax - dy;

  if (dy >= content_height)
  {
    posy = ymin;
  }

  if (posy < ymin) posy = ymin;
  if (posy > max_posy)
  {
    if (max_posy < ymin) max_posy = ymin;
    posy = max_posy;
  }

  ih->data->posy = posy;

  if (content_height > dy && dy > 0)
  {
    double scrollable_range = content_height - dy;
    CGFloat double_value = (CGFloat)((posy - ymin) / scrollable_range);

    if (double_value < 0.0) double_value = 0.0;
    if (double_value > 1.0) double_value = 1.0;

    [scroller setDoubleValue:double_value];

    IupCocoaCanvasView* canvas_view = cocoaCanvasGetCanvasView(ih);
    [canvas_view setNeedsDisplay:YES];
  }

  return 1;
}

static char* cocoaCanvasGetCGContextAttrib(Ihandle* ih)
{
  (void)ih;
  CGContextRef cg_context = [[NSGraphicsContext currentContext] CGContext];
  return (char*)cg_context;
}

static char* cocoaCanvasGetDrawableAttrib(Ihandle* ih)
{
  return cocoaCanvasGetCGContextAttrib(ih);
}

static char* cocoaCanvasGetNSViewAttrib(Ihandle* ih)
{
  IupCocoaCanvasView* canvas_view = cocoaCanvasGetCanvasView(ih);
  return (char*)canvas_view;
}

static char* cocoaCanvasGetDrawSizeAttrib(Ihandle* ih)
{
  IupCocoaCanvasView* canvas_view = cocoaCanvasGetCanvasView(ih);
  NSRect the_frame = [canvas_view bounds];
  int w = iupROUND(the_frame.size.width);
  int h = iupROUND(the_frame.size.height);
  return iupStrReturnIntInt(w, h, 'x');
}

static char* cocoaCanvasGetNativeFocusRingAttrib(Ihandle* ih)
{
  IupCocoaCanvasView* canvas_view = cocoaCanvasGetCanvasView(ih);
  return iupStrReturnBoolean([canvas_view useNativeFocusRing]);
}

static char* cocoaCanvasGetScrollVisibleAttrib(Ihandle* ih)
{
  int scroll_visible = 0;

  NSScroller* horiz_scroller = cocoaCanvasGetScroller(ih, 0);
  NSScroller* vert_scroller = cocoaCanvasGetScroller(ih, 1);

  if (horiz_scroller && ![horiz_scroller isHidden])
    scroll_visible |= 1;
  if (vert_scroller && ![vert_scroller isHidden])
    scroll_visible |= 2;

  if (scroll_visible == 3)
    return "YES";
  else if (scroll_visible == 1)
    return "HORIZONTAL";
  else if (scroll_visible == 2)
    return "VERTICAL";
  else
    return "NO";
}

static int cocoaCanvasSetNativeFocusRingAttrib(Ihandle* ih, const char* value)
{
  IupCocoaCanvasView* canvas_view = cocoaCanvasGetCanvasView(ih);
  [canvas_view setUseNativeFocusRing:(bool)iupStrBoolean(value)];
  return 1;
}

static NSScroller* cocoaCanvasCreateScroller(IupCocoaCanvasView* canvas_view, int vert)
{
  CGFloat sb_size = iupdrvGetScrollbarSize();
  NSRect initial_frame = vert ? NSMakeRect(0, 0, sb_size, 3 * sb_size) : NSMakeRect(0, 0, 3 * sb_size, sb_size);
  NSScroller* scroller = [[NSScroller alloc] initWithFrame:initial_frame];
  [scroller setScrollerStyle:NSScrollerStyleLegacy];
  [scroller setEnabled:YES];
  [scroller setDoubleValue:0.0];
  [scroller setTarget:canvas_view];
  [scroller setAction:@selector(scrollerAction:)];
  return scroller;
}

static int cocoaCanvasMapMethod(Ihandle* ih)
{
  IupCocoaCanvasContainer* extra_parent = [[IupCocoaCanvasContainer alloc] initWithFrame:NSZeroRect];

  IupCocoaCanvasView* canvas_view = [[IupCocoaCanvasView alloc] initWithFrame:NSZeroRect ih:ih];
  iupAttribSet(ih, "_IUPCOCOA_CANVAS_VIEW", (char*)canvas_view);

  ih->data->sb = iupBaseGetScrollbar(ih);

  if (ih->data->sb ||
      iupStrEqual(ih->iclass->name, "flatscrollbox") ||
      iupStrEqual(ih->iclass->name, "scrollbox"))
  {
    [extra_parent setClipsToBounds:YES];
  }

  NSNotificationCenter* notification_center = [NSNotificationCenter defaultCenter];

  [canvas_view setPostsFrameChangedNotifications:YES];
  [notification_center addObserver:canvas_view
                          selector:@selector(frameDidChangeNotification:)
                              name:NSViewFrameDidChangeNotification
                            object:canvas_view];

  [notification_center addObserver:canvas_view
                          selector:@selector(globalFrameDidChangeNotification:)
                              name:NSWindowDidMoveNotification
                            object:nil];
  [notification_center addObserver:canvas_view
                          selector:@selector(globalFrameDidChangeNotification:)
                              name:NSWindowDidChangeScreenNotification
                            object:nil];

  [extra_parent addSubview:canvas_view];
  [canvas_view release];

  if (ih->data->sb)
  {
    if (iupAttribGetBoolean(ih, "BORDER"))
    {
      [extra_parent setDrawsBorder:YES];
      iupAttribSet(ih, "_IUPCOCOA_CANVAS_BORDER", "1");
    }

    if (ih->data->sb & IUP_SB_HORIZ)
    {
      NSScroller* h_scroller = cocoaCanvasCreateScroller(canvas_view, 0);
      [extra_parent addSubview:h_scroller];
      [h_scroller release];
      iupAttribSet(ih, "_IUPCOCOA_CANVAS_SBHORIZ", (char*)h_scroller);
    }
    if (ih->data->sb & IUP_SB_VERT)
    {
      NSScroller* v_scroller = cocoaCanvasCreateScroller(canvas_view, 1);
      [extra_parent addSubview:v_scroller];
      [v_scroller release];
      iupAttribSet(ih, "_IUPCOCOA_CANVAS_SBVERT", (char*)v_scroller);
    }
  }

  ih->handle = extra_parent;
  iupAttribSet(ih, "_IUP_EXTRAPARENT", (char*)extra_parent);

  iupcocoaSetAssociatedViews(ih, canvas_view, extra_parent);
  objc_setAssociatedObject(canvas_view, IHANDLE_ASSOCIATED_OBJ_KEY, (id)ih, OBJC_ASSOCIATION_ASSIGN);

  iupcocoaAddToParent(ih);

  IupSourceDragAssociatedData* source_drag = cocoaSourceDragCreateAssociatedData(ih, canvas_view, canvas_view);
  cocoaTargetDropCreateAssociatedData(ih, canvas_view, canvas_view);
  [source_drag setDefaultFilePromiseName:@"IupCanvas.png"];

  cocoaCanvasSetBgColorAttrib(ih, iupAttribGet(ih, "BGCOLOR"));

  cocoaCanvasSetDXAttrib(ih, NULL);
  cocoaCanvasSetDYAttrib(ih, NULL);

  if (IupGetCallback(ih, "DROPFILES_CB"))
    iupAttribSet(ih, "DROPFILESTARGET", "YES");

  return IUP_NOERROR;
}

#ifndef GNUSTEP
static NSApplicationPresentationOptions cocoa_grab_saved_options = 0;
static Ihandle* cocoa_grab_ih = NULL;

static void cocoaCanvasKeyboardUngrab(Ihandle* ih)
{
  if (ih != cocoa_grab_ih)
    return;

  cocoa_grab_ih = NULL;
  @try
  {
    [NSApp setPresentationOptions:cocoa_grab_saved_options];
  }
  @catch (NSException* exception)
  {
    (void)exception;
  }
}
#endif

IUP_SDK_API void iupdrvCanvasKeyboardGrab(Ihandle* ih, int grab)
{
#ifndef GNUSTEP
  if (!grab)
  {
    if (iupAttribGet(ih, "_IUPCANVAS_GRAB_ACTIVE"))
    {
      cocoaCanvasKeyboardUngrab(ih);
      iupCanvasKeyboardGrabChanged(ih, 0);
    }
    return;
  }

  if (!cocoa_grab_ih)
    cocoa_grab_saved_options = [NSApp presentationOptions];

  @try
  {
    NSApplicationPresentationOptions options = cocoa_grab_saved_options | NSApplicationPresentationDisableProcessSwitching |
                                               NSApplicationPresentationDisableHideApplication;
    if (!(options & NSApplicationPresentationHideDock))
      options |= NSApplicationPresentationAutoHideDock;
    [NSApp setPresentationOptions:options];
    cocoa_grab_ih = ih;
    iupCanvasKeyboardGrabChanged(ih, 1);
  }
  @catch (NSException* exception)
  {
    (void)exception;
    iupCanvasKeyboardGrabChanged(ih, 0);
  }
#else
  if (grab)
    iupCanvasKeyboardGrabChanged(ih, 0);
#endif
}

IUP_SDK_API void iupdrvCanvasPointerGrab(Ihandle* ih, const char* mode)
{
  if (!mode)
  {
    if (iupAttribGet(ih, "_IUPCOCOA_PGRAB_LOCK"))
    {
      iupAttribSet(ih, "_IUPCOCOA_PGRAB_LOCK", NULL);
#ifndef GNUSTEP
      CGAssociateMouseAndMouseCursorPosition(true);
#endif
      iupdrvBaseSetCursorAttrib(ih, iupAttribGetStr(ih, "CURSOR"));
      iupCanvasPointerGrabChanged(ih, NULL);
    }
    return;
  }

#ifndef GNUSTEP
  if (iupStrEqual(mode, "LOCK") && CGAssociateMouseAndMouseCursorPosition(false) == kCGErrorSuccess)
  {
    iupAttribSet(ih, "_IUPCOCOA_PGRAB_LOCK", "1");
    iupdrvBaseSetCursorAttrib(ih, "NONE");
    iupCanvasPointerGrabChanged(ih, mode);
    return;
  }
#endif

  iupCanvasPointerGrabChanged(ih, NULL);
}

static void cocoaCanvasUnMapMethod(Ihandle* ih)
{
  if (iupAttribGet(ih, "_IUPCOCOA_PGRAB_LOCK"))
  {
    iupAttribSet(ih, "_IUPCOCOA_PGRAB_LOCK", NULL);
#ifndef GNUSTEP
    CGAssociateMouseAndMouseCursorPosition(true);
#endif
    iupAttribSet(ih, "_IUPCANVAS_PGRAB_ACTIVE", NULL);
  }

#ifndef GNUSTEP
  if (iupAttribGet(ih, "_IUPCANVAS_GRAB_ACTIVE"))
  {
    cocoaCanvasKeyboardUngrab(ih);
    iupAttribSet(ih, "_IUPCANVAS_GRAB_ACTIVE", NULL);
  }
#endif

  IupCocoaCanvasView* canvas_view = cocoaCanvasGetCanvasView(ih);

  if (canvas_view)
  {
    [[NSNotificationCenter defaultCenter] removeObserver:canvas_view];
    objc_setAssociatedObject(canvas_view, IHANDLE_ASSOCIATED_OBJ_KEY, nil, OBJC_ASSOCIATION_ASSIGN);
  }

  {
    NSScroller* h_scroller = cocoaCanvasGetScroller(ih, 0);
    NSScroller* v_scroller = cocoaCanvasGetScroller(ih, 1);
    if (h_scroller)
      [h_scroller setTarget:nil];
    if (v_scroller)
      [v_scroller setTarget:nil];
  }

  cocoaTargetDropDestroyAssociatedData(ih);
  cocoaSourceDragDestroyAssociatedData(ih);

  iupcocoaCommonBaseDestroyContextMenu(ih);

  NSBitmapImageRep* canvas_buffer = (NSBitmapImageRep*)iupAttribGet(ih, "_IUPCOCOA_CANVAS_BUFFER");
  if (canvas_buffer)
  {
    [canvas_buffer release];
    iupAttribSet(ih, "_IUPCOCOA_CANVAS_BUFFER", NULL);
  }

  iupcocoaRemoveFromParent(ih);
  iupcocoaSetAssociatedViews(ih, nil, nil);

  NSView* extra_parent = (NSView*)ih->handle;
  if (extra_parent)
  {
    [extra_parent release];
  }

  ih->handle = NULL;
  iupAttribSet(ih, "_IUPCOCOA_CANVAS_VIEW", NULL);
  iupAttribSet(ih, "_IUP_EXTRAPARENT", NULL);
  iupAttribSet(ih, "_IUPCOCOA_CANVAS_SBHORIZ", NULL);
  iupAttribSet(ih, "_IUPCOCOA_CANVAS_SBVERT", NULL);
}

static void cocoaCanvasLayoutUpdateMethod(Ihandle* ih)
{
  iupdrvBaseLayoutUpdateMethod(ih);

  cocoaCanvasUpdateChildLayout(ih);

  if (ih->data->sb)
  {
    cocoaCanvasSetDXAttrib(ih, NULL);
    cocoaCanvasSetDYAttrib(ih, NULL);
  }
}

static void cocoaCanvasComputeNaturalSizeMethod(Ihandle* ih, int* w, int* h, int* expand)
{
  int natural_w = ih->naturalwidth;
  int natural_h = ih->naturalheight;

  if (natural_w == 0) natural_w = 1;
  if (natural_h == 0) natural_h = 1;

  *w = natural_w;
  *h = natural_h;
  *expand = iupAttribGetBoolean(ih, "EXPAND");

  if (ih->data->sb)
  {
    int sb_size = iupdrvGetScrollbarSize();
    if ((ih->data->sb & IUP_SB_VERT) && !iupAttribGetBoolean(ih, "YHIDDEN"))
      *w += sb_size;
    if ((ih->data->sb & IUP_SB_HORIZ) && !iupAttribGetBoolean(ih, "XHIDDEN"))
      *h += sb_size;
  }
}

static void* cocoaCanvasGetInnerNativeContainerHandleMethod(Ihandle* ih, Ihandle* child)
{
  (void)child;
  NSView* extra_parent = (NSView*)iupAttribGet(ih, "_IUP_EXTRAPARENT");
  if (extra_parent)
    return (void*)extra_parent;
  return ih->handle;
}

IUP_SDK_API void iupdrvCanvasInitClass(Iclass* ic)
{
  /* Driver Dependent Class functions */
  ic->Map = cocoaCanvasMapMethod;
  ic->UnMap = cocoaCanvasUnMapMethod;
  ic->LayoutUpdate = cocoaCanvasLayoutUpdateMethod;
  ic->ComputeNaturalSize = cocoaCanvasComputeNaturalSizeMethod;
  ic->GetInnerNativeContainerHandle = cocoaCanvasGetInnerNativeContainerHandleMethod;

  iupClassRegisterCallback(ic, "GESTURE_CB", "iiiidd");

  /* Visual */
  iupClassRegisterAttribute(ic, "BGCOLOR", NULL, cocoaCanvasSetBgColorAttrib, IUPAF_SAMEASSYSTEM, "DLGBGCOLOR", IUPAF_DEFAULT);

  /* IupCanvas only */
  iupClassRegisterAttribute(ic, "DRAWSIZE", cocoaCanvasGetDrawSizeAttrib, NULL, NULL, NULL, IUPAF_READONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "UPDATERECT", NULL, cocoaCanvasSetUpdateRectAttrib, NULL, NULL, IUPAF_WRITEONLY|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "DX", NULL, cocoaCanvasSetDXAttrib, NULL, NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "DY", NULL, cocoaCanvasSetDYAttrib, NULL, NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "POSX", iupCanvasGetPosXAttrib, cocoaCanvasSetPosXAttrib, "0", NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "POSY", iupCanvasGetPosYAttrib, cocoaCanvasSetPosYAttrib, "0", NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "XAUTOHIDE", NULL, NULL, "YES", NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "YAUTOHIDE", NULL, NULL, "YES", NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SCROLLVISIBLE", cocoaCanvasGetScrollVisibleAttrib, NULL, NULL, NULL, IUPAF_READONLY|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "DRAWABLE", cocoaCanvasGetDrawableAttrib, NULL, NULL, NULL, IUPAF_NO_STRING|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "CGCONTEXT", cocoaCanvasGetCGContextAttrib, NULL, NULL, NULL, IUPAF_NO_STRING|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "NSVIEW", cocoaCanvasGetNSViewAttrib, NULL, NULL, NULL, IUPAF_NO_STRING|IUPAF_NO_INHERIT|IUPAF_READONLY);

  iupClassRegisterAttribute(ic, "NATIVEFOCUSRING", cocoaCanvasGetNativeFocusRingAttrib, cocoaCanvasSetNativeFocusRingAttrib, "NO", NULL, IUPAF_NO_INHERIT);

  /* Not Supported */
  iupClassRegisterAttribute(ic, "BACKINGSTORE", NULL, NULL, "YES", NULL, IUPAF_NOT_SUPPORTED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TOUCH", NULL, NULL, NULL, NULL, IUPAF_NOT_SUPPORTED|IUPAF_NO_INHERIT);
}
