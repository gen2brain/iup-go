/** \file
 * \brief IupPopover control for Cocoa
 *
 * See Copyright Notice in "iup.h"
 */

#include <string.h>

#include "iup.h"
#include "iupcbs.h"

#include "iup_object.h"
#include "iup_layout.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_class.h"
#include "iup_popover.h"

#include "iupcocoa_drv.h"


static const void* POPOVER_DELEGATE_KEY = @"POPOVER_DELEGATE_KEY";

/* Margin to prevent content clipping at NSPopover's rounded corners */
#define COCOA_POPOVER_CORNER_MARGIN 8

@interface IupCocoaPopoverDelegate : NSObject <NSPopoverDelegate>
{
  Ihandle* _ih;
}
@property(nonatomic, assign) NSTimeInterval lastCloseTime;
- (instancetype)initWithIhandle:(Ihandle*)ih;
@end

@implementation IupCocoaPopoverDelegate
@synthesize lastCloseTime = _lastCloseTime;

- (instancetype)initWithIhandle:(Ihandle*)ih
{
  self = [super init];
  if (self)
  {
    _ih = ih;
  }
  return self;
}

- (void)popoverDidClose:(NSNotification*)notification
{
  self.lastCloseTime = [NSDate timeIntervalSinceReferenceDate];

  IFni show_cb = (IFni)IupGetCallback(_ih, "SHOW_CB");
  if (show_cb)
    show_cb(_ih, IUP_HIDE);
}

- (void)popoverWillShow:(NSNotification*)notification
{
  IFni show_cb = (IFni)IupGetCallback(_ih, "SHOW_CB");
  if (show_cb)
    show_cb(_ih, IUP_SHOW);
}

- (BOOL)popoverShouldDetach:(NSPopover*)popover
{
  return NO;
}

@end


@interface IupCocoaPopoverContentView : NSView
{
  Ihandle* _ih;
}
- (instancetype)initWithIhandle:(Ihandle*)ih;
@end

@implementation IupCocoaPopoverContentView

- (instancetype)initWithIhandle:(Ihandle*)ih
{
  self = [super initWithFrame:NSZeroRect];
  if (self)
  {
    _ih = ih;
  }
  return self;
}

- (BOOL)isFlipped
{
  return YES;
}

@end


@interface IupCocoaPopoverViewController : NSViewController
{
  Ihandle* _ih;
  BOOL _viewLoaded;
}
- (instancetype)initWithIhandle:(Ihandle*)ih;
@end

@implementation IupCocoaPopoverViewController

- (instancetype)initWithIhandle:(Ihandle*)ih
{
  self = [super initWithNibName:nil bundle:nil];
  if (self)
  {
    _ih = ih;
  }
  return self;
}

- (void)loadView
{
  if (_viewLoaded)
    return;
  _viewLoaded = YES;
  IupCocoaPopoverContentView* content_view = [[IupCocoaPopoverContentView alloc] initWithIhandle:_ih];
  self.view = content_view;
  [content_view release];
}

@end


static int cocoaPopoverSetVisibleAttrib(Ihandle* ih, const char* value)
{
  NSPopover* popover;

  if (iupStrBoolean(value))
  {
    Ihandle* anchor = (Ihandle*)iupAttribGet(ih, "_IUP_POPOVER_ANCHOR");
    NSView* anchor_view;
    NSRect anchor_rect = NSZeroRect;
    int ax, ay, aw, ah;
    id anchor_handle = (id)iupPopoverGetAnchorHandle(ih, &ax, &ay, &aw, &ah);
    BOOL is_area;

    if (!anchor_handle)
      return 0;
    is_area = (anchor_handle != (id)anchor->handle);

    if (!ih->handle)
    {
      if (IupMap(ih) == IUP_ERROR)
        return 0;
    }

    popover = (NSPopover*)ih->handle;

    /* A transient popover is dismissed by the same click that re-triggers the anchor, which would reopen it. */
    {
      IupCocoaPopoverDelegate* popover_delegate = objc_getAssociatedObject(popover, POPOVER_DELEGATE_KEY);
      if (popover_delegate && ([NSDate timeIntervalSinceReferenceDate] - [popover_delegate lastCloseTime]) < 0.25)
        return 0;
    }

    if (is_area)
    {
      anchor_view = iupcocoaCommonBaseLayoutGetParentView(anchor);
      if (anchor_view)
      {
        NSRect bounds = [anchor_view bounds];
        if ([anchor_view isFlipped])
          anchor_rect = NSMakeRect(ax, ay, aw, ah);
        else
          anchor_rect = NSMakeRect(ax, bounds.size.height - ay - ah, aw, ah);
      }
    }
    else
    {
      anchor_view = iupcocoaGetMainView(anchor);
      if (!anchor_view)
        anchor_view = iupcocoaGetRootView(anchor);
      if (anchor_view)
      {
        anchor_rect = [anchor_view bounds];
        if (iupAttribGet(ih, "ANCHORRECT"))
        {
          int rw = aw > 0 ? aw : 1, rh = ah > 0 ? ah : 1;
          if ([anchor_view isFlipped])
            anchor_rect = NSMakeRect(ax, ay, rw, rh);
          else
            anchor_rect = NSMakeRect(ax, anchor_rect.size.height - ay - rh, rw, rh);
        }
      }
    }

    if (anchor_view)
    {
      int position = iupPopoverGetPosition(ih);
      NSRectEdge edge;
      NSRect positioning_rect = NSMakeRect(0, 0, anchor_rect.size.width, anchor_rect.size.height);
      NSSize popover_size;

      if (ih->firstchild)
      {
        int margin = COCOA_POPOVER_CORNER_MARGIN;

        iupLayoutCompute(ih);

        NSSize content_size = NSMakeSize(ih->currentwidth + 2 * margin, ih->currentheight + 2 * margin);
        [popover setContentSize:content_size];

        NSView* content_view = (NSView*)iupAttribGet(ih, "_IUP_COCOA_CONTENT_VIEW");
        if (content_view)
          [content_view setFrameSize:content_size];

        iupLayoutUpdate(ih);
      }

      popover_size = [popover contentSize];

      switch (position)
      {
      case IUP_POPOVER_TOP:
      case IUP_POPOVER_TOPLEFT:
      case IUP_POPOVER_TOPRIGHT:
        edge = NSRectEdgeMinY;
        break;
      case IUP_POPOVER_LEFT:
      case IUP_POPOVER_LEFTTOP:
      case IUP_POPOVER_LEFTBOTTOM:
        edge = NSRectEdgeMinX;
        break;
      case IUP_POPOVER_RIGHT:
      case IUP_POPOVER_RIGHTTOP:
      case IUP_POPOVER_RIGHTBOTTOM:
        edge = NSRectEdgeMaxX;
        break;
      default:
        edge = NSRectEdgeMaxY;
        break;
      }

      switch (position)
      {
      case IUP_POPOVER_BOTTOMLEFT:
      case IUP_POPOVER_TOPLEFT:
        positioning_rect = NSMakeRect(0, 0, popover_size.width, positioning_rect.size.height);
        break;
      case IUP_POPOVER_BOTTOMRIGHT:
      case IUP_POPOVER_TOPRIGHT:
        positioning_rect = NSMakeRect(positioning_rect.size.width - popover_size.width, 0, popover_size.width, positioning_rect.size.height);
        break;
      case IUP_POPOVER_LEFTTOP:
      case IUP_POPOVER_RIGHTTOP:
        positioning_rect = NSMakeRect(0, 0, positioning_rect.size.width, popover_size.height);
        break;
      case IUP_POPOVER_LEFTBOTTOM:
      case IUP_POPOVER_RIGHTBOTTOM:
        positioning_rect = NSMakeRect(0, positioning_rect.size.height - popover_size.height, positioning_rect.size.width, popover_size.height);
        break;
      }

      if (![anchor_view isFlipped])
      {
        positioning_rect.origin.y = anchor_rect.size.height - positioning_rect.origin.y - positioning_rect.size.height;
        if (edge == NSRectEdgeMinY)
          edge = NSRectEdgeMaxY;
        else if (edge == NSRectEdgeMaxY)
          edge = NSRectEdgeMinY;
      }

      positioning_rect.origin.x += anchor_rect.origin.x;
      positioning_rect.origin.y += anchor_rect.origin.y;

      NSView* positioning_view = anchor_view;

      {
        int offsetx = iupAttribGetInt(ih, "OFFSETX");
        int offsety = iupAttribGetInt(ih, "OFFSETY");

        if (offsetx != 0 || offsety != 0)
        {
          NSView* content_view = [[anchor_view window] contentView];
          if (content_view)
          {
            positioning_rect = [anchor_view convertRect:positioning_rect toView:content_view];
            positioning_view = content_view;

            if ([content_view isFlipped] != [anchor_view isFlipped])
            {
              if (edge == NSRectEdgeMinY)
                edge = NSRectEdgeMaxY;
              else if (edge == NSRectEdgeMaxY)
                edge = NSRectEdgeMinY;
            }
          }

          positioning_rect.origin.x += offsetx;
          positioning_rect.origin.y += [positioning_view isFlipped] ? offsety : -offsety;
        }
      }

      int autohide = iupAttribGetBoolean(ih, "AUTOHIDE");
      [popover setBehavior:autohide ? NSPopoverBehaviorTransient : NSPopoverBehaviorApplicationDefined];

      [popover showRelativeToRect:positioning_rect ofView:positioning_view preferredEdge:edge];
#ifdef GNUSTEP
      {
        NSWindow* panel = [[[popover contentViewController] view] window];
        if (panel)
        {
          NSRect screen_anchor = [[anchor_view window] convertRectToScreen:[anchor_view convertRect:anchor_rect toView:nil]];
          NSSize panel_size = [panel frame].size;
          int x, y;

          iupPopoverCalcPosition(ih, iupROUND(screen_anchor.origin.x), iupcocoaComputeIupScreenHeightFromCartesian(iupROUND(NSMaxY(screen_anchor))),
                                 iupROUND(screen_anchor.size.width), iupROUND(screen_anchor.size.height),
                                 iupROUND(panel_size.width), iupROUND(panel_size.height), &x, &y);
          [panel setFrameOrigin:NSMakePoint(x, iupcocoaComputeCartesianScreenHeightFromIup(y + iupROUND(panel_size.height)))];
        }
      }
#endif
    }
  }
  else
  {
    if (ih->handle)
    {
      popover = (NSPopover*)ih->handle;
      [popover performClose:nil];
    }
  }

  return 0;
}

static char* cocoaPopoverGetVisibleAttrib(Ihandle* ih)
{
  NSPopover* popover;

  if (!ih->handle)
    return "NO";

  popover = (NSPopover*)ih->handle;
  return iupStrReturnBoolean([popover isShown]);
}

static void cocoaPopoverLayoutUpdateMethod(Ihandle* ih)
{
  if (ih->firstchild)
  {
    int margin = COCOA_POPOVER_CORNER_MARGIN;
    ih->iclass->SetChildrenPosition(ih, margin, margin);
    iupLayoutUpdate(ih->firstchild);
  }
}

static int cocoaPopoverMapMethod(Ihandle* ih)
{
  NSPopover* popover;
  IupCocoaPopoverViewController* view_controller;
  IupCocoaPopoverDelegate* delegate;

  popover = [[NSPopover alloc] init];
  if (!popover)
    return IUP_ERROR;

  view_controller = [[IupCocoaPopoverViewController alloc] initWithIhandle:ih];
  [popover setContentViewController:view_controller];
  [view_controller release];

  delegate = [[IupCocoaPopoverDelegate alloc] initWithIhandle:ih];
  [popover setDelegate:delegate];
  objc_setAssociatedObject(popover, POPOVER_DELEGATE_KEY, delegate, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
  [delegate release];

  ih->handle = popover;

  iupAttribSet(ih, "_IUP_COCOA_CONTENT_VIEW", (char*)[view_controller view]);

  return IUP_NOERROR;
}

static void cocoaPopoverUnMapMethod(Ihandle* ih)
{
  NSPopover* popover = (NSPopover*)ih->handle;

  if (popover)
  {
    if ([popover isShown])
      [popover performClose:nil];

    IupCocoaPopoverDelegate* delegate = objc_getAssociatedObject(popover, POPOVER_DELEGATE_KEY);
    if (delegate)
    {
      [popover setDelegate:nil];
      objc_setAssociatedObject(popover, POPOVER_DELEGATE_KEY, nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    }

    [popover release];
  }

  ih->handle = NULL;
}

static void* cocoaPopoverGetInnerNativeContainerHandleMethod(Ihandle* ih, Ihandle* child)
{
  (void)child;
  return iupAttribGet(ih, "_IUP_COCOA_CONTENT_VIEW");
}

IUP_SDK_API void iupdrvPopoverInitClass(Iclass* ic)
{
  ic->Map = cocoaPopoverMapMethod;
  ic->UnMap = cocoaPopoverUnMapMethod;
  ic->LayoutUpdate = cocoaPopoverLayoutUpdateMethod;
  ic->GetInnerNativeContainerHandle = cocoaPopoverGetInnerNativeContainerHandleMethod;

  iupClassRegisterAttribute(ic, "VISIBLE", cocoaPopoverGetVisibleAttrib, cocoaPopoverSetVisibleAttrib, NULL, NULL, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);

}
