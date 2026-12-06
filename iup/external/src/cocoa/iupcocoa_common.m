/** \file
 * \brief Cocoa Base Functions
 *
 * See Copyright Notice in "iup.h"
 */

#include <string.h>
#include <unistd.h>

#import <CoreGraphics/CoreGraphics.h>

#include "iup.h"
#include "iupcbs.h"

#include "iup_object.h"
#include "iup_childtree.h"
#include "iup_key.h"
#include "iup_str.h"
#include "iup_class.h"
#include "iup_attrib.h"
#include "iup_image.h"
#include "iup_drv.h"
#include "iup_drvinfo.h"
#include "iup_drvfont.h"
#include "iup_markup.h"

#include "iupcocoa_drv.h"

#ifdef GNUSTEP
static char iupGnustepTrackingAreasKey;
static char iupGnustepTrackingTagKey;

/* No-op stubs for AppKit methods GNUstep lacks; the feature does nothing instead of crashing */

@implementation NSControl (IupGnustepShimImpl)
- (void)setUsesSingleLineMode:(BOOL)flag       { (void)flag; }
- (void)setLineBreakMode:(NSLineBreakMode)mode { (void)mode; }
- (void)setTruncatesLastVisibleLine:(BOOL)flag { (void)flag; }
- (void)setControlSize:(NSInteger)size         { (void)size; }
- (NSSize)fittingSize                          { return [self cell] ? [[self cell] cellSize] : [self frame].size; }
@end

/* NSCell base does not declare setTextColor:, and some call sites get a plain NSCell */
@implementation NSCell (IupGnustepShimImpl)
- (void)setTextColor:(NSColor*)color { (void)color; }
@end

@implementation NSSlider (IupGnustepShimImpl)
/* GNUstep derives orientation from cell bounds; nothing to store. */
- (void)setVertical:(BOOL)flag { (void)flag; }
@end

@implementation NSView (IupGnustepShimImpl)
- (void)setClipsToBounds:(BOOL)flag { (void)flag; }
- (void)setAccessibilityLabel:(NSString*)label { (void)label; }
- (NSSize)fittingSize { return [self frame].size; }
- (NSRect)convertRectToBacking:(NSRect)rect { return rect; }
/* Tracking areas map to GNUstep tracking rects; GNUstep clips each rect to the visible rect on every event */
- (void)updateTrackingAreas { }
- (NSArray*)trackingAreas
{
  NSArray* areas = objc_getAssociatedObject(self, &iupGnustepTrackingAreasKey);
  return areas ? [[areas copy] autorelease] : @[];
}
- (void)addTrackingArea:(NSTrackingArea*)area
{
  NSMutableArray* areas;
  NSRect rect;
  NSTrackingRectTag tag;

  if (!area)
    return;

  areas = objc_getAssociatedObject(self, &iupGnustepTrackingAreasKey);
  rect = [area rect];

  if (!areas)
  {
    areas = [NSMutableArray array];
    objc_setAssociatedObject(self, &iupGnustepTrackingAreasKey, areas, OBJC_ASSOCIATION_RETAIN);
  }

  if (([area options] & NSTrackingInVisibleRect) || NSEqualRects(rect, [self bounds]))
    rect = NSMakeRect(-1.0e7, -1.0e7, 2.0e7, 2.0e7);

  tag = [self addTrackingRect:rect owner:[area owner] userData:NULL assumeInside:NO];
  objc_setAssociatedObject(area, &iupGnustepTrackingTagKey, [NSNumber numberWithInteger:tag], OBJC_ASSOCIATION_RETAIN);
  [areas addObject:area];
}
- (void)removeTrackingArea:(NSTrackingArea*)area
{
  NSMutableArray* areas;
  NSNumber* tag;

  if (!area)
    return;

  areas = objc_getAssociatedObject(self, &iupGnustepTrackingAreasKey);
  tag = objc_getAssociatedObject(area, &iupGnustepTrackingTagKey);
  if (tag)
    [self removeTrackingRect:[tag integerValue]];
  [areas removeObject:area];
}
/* viewWillDraw is a 10.5+ hook GNUstep doesn't invoke; subclasses call super. */
- (void)viewWillDraw { }
/* NSLayoutAnchor/constraints absent; empty array so iterators find nothing to remove. */
- (NSArray*)constraints { return @[]; }
- (void)removeConstraints:(NSArray*)constraints { (void)constraints; }
@end

@implementation NSApplication (IupGnustepShimImpl)
- (void)setHelpMenu:(NSMenu*)menu    { (void)menu; }
- (NSInteger)activationPolicy        { return 0; /* NSApplicationActivationPolicyRegular */ }
- (BOOL)setActivationPolicy:(NSInteger)policy { (void)policy; return YES; }
- (id)effectiveAppearance            { return nil; }
- (id)dockTile                       { return nil; }
@end

@implementation NSColor (IupGnustepShimImpl)
+ (NSColor*)linkColor                         { return [NSColor blueColor]; }
+ (NSColor*)selectedContentBackgroundColor    { return [NSColor selectedTextBackgroundColor]; }
+ (NSColor*)underPageBackgroundColor          { return [NSColor windowBackgroundColor]; }
+ (NSColor*)separatorColor                    { return [NSColor gridColor]; }
+ (NSColor*)controlAccentColor                { return [NSColor alternateSelectedControlColor]; }
+ (NSColor*)unemphasizedSelectedContentBackgroundColor { return [NSColor selectedControlColor]; }
@end

@implementation NSObject (IupGnustepAccessibility)
- (void)setAccessibilityRole:(NSString*)role      { (void)role; }
- (void)setAccessibilityParent:(id)parent         { (void)parent; }
- (void)setAccessibilityTabs:(NSArray*)tabs       { (void)tabs; }
- (void)setAccessibilityChildren:(NSArray*)children { (void)children; }
- (void)setAccessibilityHelp:(NSString*)help      { (void)help; }
@end

/* GNUstep has no content tint; the colored title path above already covers FGCOLOR. */
@implementation NSButton (IupGnustepShimImpl)
- (void)setContentTintColor:(NSColor*)color { (void)color; }
@end

/* GNUstep has only the primitive attributesAtIndex:effectiveRange: and ignores the reverse option */
@implementation NSAttributedString (IupGnustepShimImpl)
- (void)enumerateAttributesInRange:(NSRange)range
                           options:(NSUInteger)options
                        usingBlock:(void (^)(NSDictionary* attributes, NSRange range, BOOL* stop))block
{
  NSUInteger location = range.location;
  NSUInteger end = NSMaxRange(range);
  BOOL stop = NO;

  (void)options;

  if (!block)
    return;

  while (location < end && !stop)
  {
    NSRange effective;
    NSDictionary* attributes = [self attributesAtIndex:location effectiveRange:&effective];

    if (effective.location < range.location)
    {
      effective.length -= range.location - effective.location;
      effective.location = range.location;
    }
    if (NSMaxRange(effective) > end)
      effective.length = end - effective.location;

    if (effective.length == 0)
      break;

    block(attributes, effective, &stop);
    location = NSMaxRange(effective);
  }
}
@end

@implementation NSTimer (IupGnustepShimImpl)
- (void)setTolerance:(NSTimeInterval)tolerance { (void)tolerance; }
@end

@implementation NSOutlineView (IupGnustepShimImpl)
- (void)setDraggingDestinationFeedbackStyle:(NSInteger)s { (void)s; }
- (void)setAllowsExpansionToolTips:(BOOL)flag { (void)flag; }
/* Batch animated insert/remove/move (10.7+) not available; fall back to -reloadData. */
- (void)insertItemsAtIndexes:(NSIndexSet*)indexes inParent:(id)parent withAnimation:(NSUInteger)options
{
  (void)indexes; (void)parent; (void)options;
  [self reloadData];
}
- (void)removeItemsAtIndexes:(NSIndexSet*)indexes inParent:(id)parent withAnimation:(NSUInteger)options
{
  (void)indexes; (void)parent; (void)options;
  [self reloadData];
}
- (void)moveItemAtIndex:(NSInteger)fromIndex inParent:(id)oldParent toIndex:(NSInteger)toIndex inParent:(id)newParent
{
  (void)fromIndex; (void)toIndex; (void)oldParent; (void)newParent;
  [self reloadData];
}
@end

@implementation NSTableView (IupGnustepShimImpl)
- (void)setDraggingDestinationFeedbackStyle:(NSInteger)s { (void)s; }
- (void)setRowSizeStyle:(NSInteger)style { (void)style; }
@end

@implementation NSWindow (IupGnustepShimImpl)
- (void)setStyleMask:(NSUInteger)mask   { (void)mask; }
- (void)toggleFullScreen:(id)sender     { (void)sender; }
+ (void)setAllowsAutomaticWindowTabbing:(BOOL)flag { (void)flag; }
@end

@implementation NSMenu (IupGnustepShimImpl)
- (void)setMinimumWidth:(CGFloat)width  { (void)width; }
@end

@implementation NSFontManager (IupGnustepShimImpl)
- (void)setTarget:(id)target { (void)target; }
@end

/* NSPasteboard 10.6+ convenience API not on GNUstep; forward to legacy equivalents. */
@implementation NSPasteboard (IupGnustepShimImpl)
- (NSInteger)clearContents
{
  [self declareTypes:[NSArray array] owner:nil];
  return [self changeCount];
}
- (BOOL)writeObjects:(NSArray*)objects
{
  BOOL ok = YES;
  for (id obj in objects)
  {
    if ([obj isKindOfClass:[NSString class]])
    {
      NSString* s = (NSString*)obj;
      [self declareTypes:@[NSStringPboardType] owner:nil];
      if (![self setString:s forType:NSStringPboardType]) ok = NO;
    }
    else if ([obj isKindOfClass:[NSURL class]])
    {
      NSURL* u = (NSURL*)obj;
      [self declareTypes:@[NSURLPboardType] owner:nil];
      if (![self setString:[u absoluteString] forType:NSURLPboardType]) ok = NO;
    }
    else if ([obj respondsToSelector:@selector(writableTypesForPasteboard:)])
    {
      NSArray* types = [obj writableTypesForPasteboard:self];
      [self declareTypes:types owner:nil];
      for (NSString* t in types)
      {
        id data = [obj pasteboardPropertyListForType:t];
        if ([data isKindOfClass:[NSData class]])
          [self setData:data forType:t];
        else if ([data isKindOfClass:[NSString class]])
          [self setString:data forType:t];
      }
    }
  }
  return ok;
}
- (NSArray*)readObjectsForClasses:(NSArray*)classArray options:(NSDictionary*)options
{
  (void)options;
  NSMutableArray* result = [NSMutableArray array];
  for (Class cls in classArray)
  {
    if (cls == [NSString class])
    {
      NSString* s = [self stringForType:NSStringPboardType];
      if (s) [result addObject:s];
    }
    else if (cls == [NSURL class])
    {
      NSString* s = [self stringForType:NSURLPboardType];
      if (s) [result addObject:[NSURL URLWithString:s]];
    }
  }
  return result;
}
- (BOOL)canReadObjectForClasses:(NSArray*)classArray options:(NSDictionary*)options
{
  (void)options;
  NSArray* available = [self types];
  for (Class cls in classArray)
  {
    if (cls == [NSString class] && [available containsObject:NSStringPboardType]) return YES;
    if (cls == [NSURL class] && [available containsObject:NSURLPboardType]) return YES;
  }
  return NO;
}
@end
#endif

const void* IHANDLE_ASSOCIATED_OBJ_KEY = @"IHANDLE_ASSOCIATED_OBJ_KEY";
const void* MAINVIEW_ASSOCIATED_OBJ_KEY = @"MAINVIEW_ASSOCIATED_OBJ_KEY";
const void* ROOTVIEW_ASSOCIATED_OBJ_KEY = @"ROOTVIEW_ASSOCIATED_OBJ_KEY";

static NSView* cocoaGetAssociatedView(Ihandle* ih, const void* key)
{
  if (NULL == ih)
    return nil;

  id root_object = (id)ih->handle;
  if (nil == root_object)
    return nil;

  if (ih->iclass->nativetype == IUP_TYPEMENU || [root_object isKindOfClass:[NSStatusItem class]])
    return nil;

  NSView* view = (NSView*)objc_getAssociatedObject(root_object, key);
  NSCAssert([view isKindOfClass:[NSView class]], @"Expected NSView");
  return view;
}

IUP_DRV_API NSView* iupcocoaGetRootView(Ihandle* ih)
{
  return cocoaGetAssociatedView(ih, ROOTVIEW_ASSOCIATED_OBJ_KEY);
}

IUP_DRV_API CGColorSpaceRef iupcocoaGetRGBColorSpace(void)
{
  static CGColorSpaceRef color_space = NULL;

  if (!color_space)
  {
#ifdef GNUSTEP
    color_space = CGColorSpaceCreateDeviceRGB();
#else
    color_space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
#endif
  }

  return color_space;
}

IUP_DRV_API NSBitmapImageRep* iupcocoaRetagBitmapRepSRGB(NSBitmapImageRep* rep)
{
#ifdef GNUSTEP
  return rep;
#else
  NSBitmapImageRep* tagged;

  if (!rep)
    return nil;

  tagged = [rep bitmapImageRepByRetaggingWithColorSpace:[NSColorSpace sRGBColorSpace]];
  if (!tagged || tagged == rep)
    return rep;

  [tagged retain];
  [rep release];
  return tagged;
#endif
}

IUP_DRV_API NSView* iupcocoaGetMainView(Ihandle* ih)
{
  return cocoaGetAssociatedView(ih, MAINVIEW_ASSOCIATED_OBJ_KEY);
}

IUP_DRV_API void iupcocoaSetAssociatedViews(Ihandle* ih, NSView* main_view, NSView* root_view)
{
  NSCAssert(ih->handle, @"Expected ih->handle to be set");

  objc_setAssociatedObject((id)ih->handle, MAINVIEW_ASSOCIATED_OBJ_KEY, main_view, OBJC_ASSOCIATION_ASSIGN);
  objc_setAssociatedObject((id)ih->handle, ROOTVIEW_ASSOCIATED_OBJ_KEY, root_view, OBJC_ASSOCIATION_ASSIGN);
}

IUP_DRV_API NSControlSize iupcocoaGetControlSize(Ihandle* ih)
{
  const char* value = iupAttribGetStr(ih, "CONTROLSIZE");
  if (iupStrEqualNoCase(value, "MINI"))
    return NSControlSizeMini;
  if (iupStrEqualNoCase(value, "SMALL"))
    return NSControlSizeSmall;
#ifndef GNUSTEP
  if (iupStrEqualNoCase(value, "LARGE"))
    return NSControlSizeLarge;
#endif
  return NSControlSizeRegular;
}

IUP_DRV_API NSFont* iupcocoaGetControlSizeFont(NSControlSize size)
{
  if (size == NSControlSizeRegular)
    return [NSFont systemFontOfSize:0];
  return [NSFont systemFontOfSize:[NSFont systemFontSizeForControlSize:size]];
}

IUP_DRV_API void iupcocoaSetViewControlSize(NSView* view, NSControlSize size)
{
  if (!view)
    return;
  if ([view respondsToSelector:@selector(setControlSize:)])
    [(NSControl*)view setControlSize:size];
  else if ([view isKindOfClass:[NSControl class]] && [[(NSControl*)view cell] respondsToSelector:@selector(setControlSize:)])
    [[(NSControl*)view cell] setControlSize:size];
}

static int cocoaHasFont(Ihandle* ih)
{
  while (ih)
  {
    char* font = iupAttribGet(ih, "FONT");
    if (font && !iupStrEqual(font, iupAttribGet(ih, "_IUPCOCOA_SIZEFONT")))
      return 1;
    ih = ih->parent;
  }
  return 0;
}

static void cocoaApplyControlSize(Ihandle* ih)
{
  NSControlSize size = iupcocoaGetControlSize(ih);
  NSView* main_view = iupcocoaGetMainView(ih);
  char* size_font = iupAttribGet(ih, "_IUPCOCOA_SIZEFONT");
  char typeface[1024];
  int font_size, is_bold, is_italic, is_underline, is_strikeout;
  int point_size;

  if (size_font)
  {
    if (iupStrEqual(iupAttribGet(ih, "FONT"), size_font))
      IupSetAttribute(ih, "FONT", NULL);
    iupAttribSet(ih, "_IUPCOCOA_SIZEFONT", NULL);
  }

  if (size == NSControlSizeRegular)
    return;

  if (!IupClassMatch(ih, "label"))
    iupcocoaSetViewControlSize(main_view, size);

  if (cocoaHasFont(ih))
    return;

  if (!iupGetFontInfo(IupGetGlobal("DEFAULTFONT"), typeface, sizeof(typeface), &font_size, &is_bold, &is_italic, &is_underline, &is_strikeout))
    return;

  point_size = (int)lroundf([NSFont systemFontSizeForControlSize:size]);
  if (point_size == font_size)
    return;

  IupSetfAttribute(ih, "FONT", "%s, %d", typeface, point_size);
  iupAttribSetStr(ih, "_IUPCOCOA_SIZEFONT", iupAttribGet(ih, "FONT"));

  if (main_view && main_view != (NSView*)ih->handle && [main_view respondsToSelector:@selector(setFont:)])
  {
    IupCocoaFont* iup_font = iupcocoaGetFont(ih);
    if (iup_font)
      [(id)main_view setFont:[iup_font nativeFont]];
  }
}

IUP_DRV_API void iupcocoaAddToParent(Ihandle* ih)
{
  NSView* parent_view = iupcocoaCommonBaseLayoutGetParentView(ih);

  NSView* child_view = iupcocoaCommonBaseLayoutGetChildView(ih);
  if (!child_view || !parent_view)
    return;

  [child_view setAutoresizingMask:NSViewMaxXMargin | NSViewMinYMargin];
  [parent_view addSubview:child_view];

  cocoaApplyControlSize(ih);
}

IUP_DRV_API void iupcocoaRemoveFromParent(Ihandle* ih)
{
  id child_handle = ih->handle;
  if([child_handle isKindOfClass:[NSView class]])
  {
    NSView* the_view = (NSView*)child_handle;
    [the_view removeFromSuperview];
  }
  else if([child_handle isKindOfClass:[NSViewController class]])
  {
    NSViewController* view_controller = (NSViewController*)child_handle;
    NSView* the_view = [view_controller view];
    [the_view removeFromSuperview];
  }
  else
  {
    if (ih->iclass->nativetype != IUP_TYPEMENU)
    {
      NSCAssert(0, @"Unexpected type for widget");
      @throw @"Unexpected type for widget";
    }
  }
}

static int cocoaUtf8SequenceLength(const unsigned char* s)
{
  unsigned char c = s[0];
  int len, i;

  if (c < 0x80)
    return 1;
  if (c >= 0xC2 && c <= 0xDF)
    len = 2;
  else if (c >= 0xE0 && c <= 0xEF)
    len = 3;
  else if (c >= 0xF0 && c <= 0xF4)
    len = 4;
  else
    return 0;

  for (i = 1; i < len; i++)
  {
    if ((s[i] & 0xC0) != 0x80)
      return 0;
  }

  if ((c == 0xE0 && s[1] < 0xA0) || (c == 0xED && s[1] > 0x9F) ||
      (c == 0xF0 && s[1] < 0x90) || (c == 0xF4 && s[1] > 0x8F))
    return 0;

  return len;
}

#define IUPCOCOA_STR_CHUNK 4096

/* the units are read a chunk at a time, one more than consumed so a surrogate pair split by the chunk is seen whole */
IUP_DRV_API NSUInteger iupcocoaStrAdvanceChars(NSString* text, NSUInteger from, NSUInteger count)
{
  NSUInteger length = [text length];
  unichar buf[IUPCOCOA_STR_CHUNK + 1];

  while (count > 0 && from < length)
  {
    NSUInteger n = length - from, limit, i = 0;
    if (n > IUPCOCOA_STR_CHUNK + 1)
      n = IUPCOCOA_STR_CHUNK + 1;
    limit = n > IUPCOCOA_STR_CHUNK ? IUPCOCOA_STR_CHUNK : n;
    [text getCharacters:buf range:NSMakeRange(from, n)];
    while (count > 0 && i < limit)
    {
      if (CFStringIsSurrogateHighCharacter(buf[i]) && i + 1 < n && CFStringIsSurrogateLowCharacter(buf[i + 1]))
        i += 2;
      else
        i++;
      count--;
    }
    from += i;
  }
  return from;
}

IUP_DRV_API NSUInteger iupcocoaStrCountChars(NSString* text, NSUInteger from, NSUInteger to)
{
  NSUInteger length = [text length], count = 0;
  unichar buf[IUPCOCOA_STR_CHUNK + 1];

  if (to > length)
    to = length;
  while (from < to)
  {
    NSUInteger n = length - from, limit, i = 0;
    if (n > IUPCOCOA_STR_CHUNK + 1)
      n = IUPCOCOA_STR_CHUNK + 1;
    limit = to - from < IUPCOCOA_STR_CHUNK ? to - from : IUPCOCOA_STR_CHUNK;
    [text getCharacters:buf range:NSMakeRange(from, n)];
    while (i < limit)
    {
      if (CFStringIsSurrogateHighCharacter(buf[i]) && i + 1 < n && CFStringIsSurrogateLowCharacter(buf[i + 1]))
        i += 2;
      else
        i++;
      count++;
    }
    from += i;
  }
  return count;
}

IUP_DRV_API NSUInteger iupcocoaStrCharToUnit(NSString* text, int pos)
{
  return iupcocoaStrAdvanceChars(text, 0, pos > 0 ? (NSUInteger)pos : 0);
}

IUP_DRV_API int iupcocoaStrUnitToChar(NSString* text, NSUInteger unit)
{
  return (int)iupcocoaStrCountChars(text, 0, unit);
}

IUP_DRV_API NSString* iupcocoaStrToNSString(const char* str)
{
  NSString* ns_string;
  const unsigned char* s;
  char* valid;
  char* d;

  if (!str)
    return nil;

  ns_string = [NSString stringWithUTF8String:str];
  if (ns_string)
    return ns_string;

  valid = (char*)malloc(strlen(str) * 3 + 1);
  if (!valid)
    return @"";

  s = (const unsigned char*)str;
  d = valid;
  while (*s)
  {
    int len = cocoaUtf8SequenceLength(s);
    if (len)
    {
      memcpy(d, s, len);
      d += len;
      s += len;
    }
    else
    {
      memcpy(d, "\xef\xbf\xbd", 3);
      d += 3;
      s++;
    }
  }
  *d = 0;

  ns_string = [NSString stringWithUTF8String:valid];
  free(valid);
  return ns_string ? ns_string : @"";
}

IUP_DRV_API int iupcocoaComputeCartesianScreenHeightFromIup(int iup_height)
{
  NSRect main_screen_frame = [[NSScreen mainScreen] frame];
  CGFloat main_screen_top = main_screen_frame.origin.y + main_screen_frame.size.height;
  CGFloat cartesian_y = main_screen_top - iup_height;
  return iupROUND(cartesian_y);
}

IUP_DRV_API int iupcocoaComputeIupScreenHeightFromCartesian(int cartesian_height)
{
  NSRect main_screen_frame = [[NSScreen mainScreen] frame];
  CGFloat main_screen_top = main_screen_frame.origin.y + main_screen_frame.size.height;
  CGFloat iup_y = main_screen_top - cartesian_height;
  return iupROUND(iup_y);
}

static void cocoaActivate(Ihandle* ih)
{
  id control = ih->handle;
  if ([control respondsToSelector:@selector(performClick:)])
  {
    [control performClick:nil];
  }
}

IUP_SDK_API void iupdrvActivate(Ihandle* ih)
{
  @autoreleasepool {
    cocoaActivate(ih);
  }
}

static void cocoaReparent(Ihandle* ih)
{
  NSView* child_view = iupcocoaCommonBaseLayoutGetChildView(ih);
  if (!child_view) return;

  NSView* old_parent_view = [child_view superview];
  NSView* new_parent_view = iupcocoaCommonBaseLayoutGetParentView(ih);

  if (old_parent_view != new_parent_view && new_parent_view)
  {
    [child_view retain];
    [child_view removeFromSuperview];
    [new_parent_view addSubview:child_view];
    [child_view release];
  }
}

IUP_SDK_API void iupdrvReparent(Ihandle* ih)
{
  @autoreleasepool {
    cocoaReparent(ih);
  }
}

IUP_DRV_API NSView* iupcocoaCommonBaseLayoutGetParentView(Ihandle* ih)
{
  NSView* specific_container = (NSView*)iupAttribGet(ih, "_IUPTAB_CONTAINER");
  if (specific_container != NULL)
  {
    NSCAssert([specific_container isKindOfClass:[NSView class]], @"Expected specific container (e.g., _IUPTAB_CONTAINER) to be an NSView");
    return specific_container;
  }

  id parent_native_handle = iupChildTreeGetNativeParentHandle(ih);
  NSView* parent_view = nil;

  if([parent_native_handle isKindOfClass:[NSWindow class]])
  {
    NSWindow* parent_window = (NSWindow*)parent_native_handle;
    parent_view = [parent_window contentView];
  }
  else if([parent_native_handle isKindOfClass:[NSBox class]])
  {
    parent_view = [(NSBox*)parent_native_handle contentView];
  }
  else if([parent_native_handle isKindOfClass:[NSView class]])
  {
    parent_view = (NSView*)parent_native_handle;
  }
  else if([parent_native_handle isKindOfClass:[NSViewController class]])
  {
    parent_view = [(NSViewController*)parent_native_handle view];
  }
  else if([parent_native_handle isKindOfClass:[NSStatusItem class]])
  {
    return nil;
  }
  else
  {
    if (ih->iclass->nativetype != IUP_TYPEMENU && parent_native_handle != nil)
    {
      NSCAssert(0, @"Unexpected type for parent widget: %@", [parent_native_handle class]);
      @throw @"Unexpected type for parent widget";
    }
  }

  return parent_view;
}

IUP_DRV_API NSView* iupcocoaCommonBaseLayoutGetChildView(Ihandle* ih)
{
  id child_handle = ih->handle;
  NSView* the_view = nil;

  if([child_handle isKindOfClass:[NSViewController class]])
  {
    child_handle = [(NSViewController*)child_handle view];
  }

  if([child_handle isKindOfClass:[NSView class]])
  {
    the_view = (NSView*)child_handle;
  }
  else
  {
    if (ih->iclass->nativetype != IUP_TYPEMENU)
    {
      NSCAssert(0, @"Unexpected type for child widget");
      @throw @"Unexpected type for child widget";
    }
  }
  return the_view;
}

#ifdef GNUSTEP
static void cocoaUpdateTrackingAreas(NSView* view)
{
  [view updateTrackingAreas];
  for (NSView* subview in [view subviews])
    cocoaUpdateTrackingAreas(subview);
}
#endif

void iupcocoaSetViewFrame(NSView* view, NSRect rect)
{
#ifdef GNUSTEP
  /* GNUstep never invalidates the area a moved view leaves behind, nor calls updateTrackingAreas */
  NSRect old_rect = [view frame];
  if (!NSEqualRects(old_rect, rect))
  {
    [[view superview] setNeedsDisplayInRect:NSUnionRect(old_rect, rect)];
    [view setFrame:rect];
    cocoaUpdateTrackingAreas(view);
    return;
  }
#endif
  [view setFrame:rect];
}

IUP_SDK_API void iupdrvBaseLayoutUpdateMethod(Ihandle* ih)
{
  NSView* parent_view = iupcocoaCommonBaseLayoutGetParentView(ih);
  if (!parent_view) return;

  NSView* child_view = iupcocoaCommonBaseLayoutGetChildView(ih);
  if (!child_view) return;

  NSRect parent_bounds = [parent_view bounds];
  NSRect child_rect;

  if ([parent_view isFlipped])
  {
    child_rect = NSMakeRect(
        ih->x,
        ih->y,
        ih->currentwidth,
        ih->currentheight
    );
  }
  else
  {
    child_rect = NSMakeRect(
        ih->x,
        parent_bounds.size.height - ih->y - ih->currentheight,
        ih->currentwidth,
        ih->currentheight
    );
  }

  iupcocoaSetViewFrame(child_view, child_rect);

  iupcocoaUpdateTip(ih);
}

@interface IUPCursorTrackingDelegate : NSObject
{
  NSCursor* _cursor;
  BOOL _hidden;
}
@property(nonatomic, retain) NSCursor* cursor;
- (void)mouseEntered:(NSEvent*)event;
- (void)mouseExited:(NSEvent*)event;
- (void)dealloc;
@end

@implementation IUPCursorTrackingDelegate
@synthesize cursor = _cursor;

- (void)mouseEntered:(NSEvent*)event
{
  if (self.cursor)
    [self.cursor set];
  else if (!_hidden)
  {
    [NSCursor hide];
    _hidden = YES;
  }
}

- (void)mouseExited:(NSEvent*)event
{
  if (_hidden)
  {
    [NSCursor unhide];
    _hidden = NO;
  }
  [[NSCursor arrowCursor] set];
}

- (void)dealloc
{
  if (_hidden)
    [NSCursor unhide];
  self.cursor = nil;
  [super dealloc];
}
@end

static const void* CURSOR_DELEGATE_ASSOCIATED_OBJ_KEY = @"CURSOR_DELEGATE_ASSOCIATED_OBJ_KEY";

static void cocoaCursorRemove(Ihandle* ih, NSView* main_view)
{
  if (!iupAttribGet(ih, "_IUPCOCOA_CURSOR_DELEGATE"))
    return;

  if (main_view)
  {
    NSTrackingArea* old_area = (NSTrackingArea*)iupAttribGet(ih, "_IUPCOCOA_TRACKINGAREA");
    if (old_area)
      [main_view removeTrackingArea:old_area];

    objc_setAssociatedObject(main_view, CURSOR_DELEGATE_ASSOCIATED_OBJ_KEY, nil, OBJC_ASSOCIATION_RETAIN);
  }

  iupAttribSet(ih, "_IUPCOCOA_CURSOR_DELEGATE", NULL);
  iupAttribSet(ih, "_IUPCOCOA_TRACKINGAREA", NULL);
}

IUP_SDK_API void iupdrvBaseUnMapMethod(Ihandle* ih)
{
  if (!ih->handle) return;

  iupcocoaCommonBaseDestroyContextMenu(ih);

  cocoaCursorRemove(ih, iupcocoaGetMainView(ih));

  iupcocoaTipsDestroy(ih);

  objc_setAssociatedObject(ih->handle, IHANDLE_ASSOCIATED_OBJ_KEY, nil, OBJC_ASSOCIATION_ASSIGN);
  objc_setAssociatedObject(ih->handle, MAINVIEW_ASSOCIATED_OBJ_KEY, nil, OBJC_ASSOCIATION_ASSIGN);
  objc_setAssociatedObject(ih->handle, ROOTVIEW_ASSOCIATED_OBJ_KEY, nil, OBJC_ASSOCIATION_ASSIGN);

  id the_handle = ih->handle;
  iupcocoaRemoveFromParent(ih);

  [the_handle release];
  ih->handle = NULL;
}

static void iupCocoaDisplayUpdate(Ihandle* ih)
{
  id the_handle = ih->handle;

  if([the_handle isKindOfClass:[NSView class]])
  {
    NSView* the_view = (NSView*)the_handle;
    [the_view setNeedsDisplay:YES];
  }
  else if([the_handle isKindOfClass:[NSViewController class]])
  {
    NSView* the_view = [(NSViewController*)the_handle view];
    [the_view setNeedsDisplay:YES];
  }

  NSView* main_view = iupcocoaGetMainView(ih);
  if (main_view && main_view != (NSView*)the_handle)
  {
    [main_view setNeedsDisplay:YES];
  }
}

static void cocoaRedrawNow(Ihandle* ih)
{
  iupCocoaDisplayUpdate(ih);
  NSView* view = iupcocoaGetMainView(ih);
  if(view)
  {
    [view displayIfNeeded];
  }
}

IUP_SDK_API void iupdrvRedrawNow(Ihandle* ih)
{
  @autoreleasepool {
    cocoaRedrawNow(ih);
  }
}

static void cocoaPostRedraw(Ihandle* ih)
{
  iupCocoaDisplayUpdate(ih);
}

IUP_SDK_API void iupdrvPostRedraw(Ihandle* ih)
{
  @autoreleasepool {
    cocoaPostRedraw(ih);
  }
}

static void cocoaScreenToClient(Ihandle* ih, int* x, int* y)
{
  NSRect main_screen = [[NSScreen mainScreen] frame];
  CGFloat main_screen_top = main_screen.origin.y + main_screen.size.height;
  NSPoint screen_point = { *x, main_screen_top - *y };

  NSView* main_view = iupcocoaGetMainView(ih);
  if (!main_view) return;

  NSWindow* the_window = [main_view window];
  if (!the_window) return;

  NSRect screen_rect = NSMakeRect(screen_point.x, screen_point.y, 0, 0);
  NSRect window_rect = [the_window convertRectFromScreen:screen_rect];

  NSPoint window_point = window_rect.origin;
  NSPoint view_point = [main_view convertPoint:window_point fromView:nil];

  if (![main_view isFlipped])
  {
    NSRect view_bounds = [main_view bounds];
    view_point.y = view_bounds.size.height - view_point.y;
  }

  *x = iupROUND(view_point.x);
  *y = iupROUND(view_point.y);
}

IUP_SDK_API void iupdrvScreenToClient(Ihandle* ih, int* x, int* y)
{
  @autoreleasepool {
    cocoaScreenToClient(ih, x, y);
  }
}

static void cocoaClientToScreen(Ihandle* ih, int* x, int* y)
{
  NSView* main_view = iupcocoaGetMainView(ih);
  if (!main_view) return;

  NSScrollView* scroll_view = [main_view enclosingScrollView];
  if (scroll_view && [scroll_view documentView] == main_view)
    main_view = [scroll_view contentView];

  NSWindow* the_window = [main_view window];
  if (!the_window) return;

  NSRect view_bounds = [main_view bounds];
  NSPoint start_point = { view_bounds.origin.x + *x, view_bounds.origin.y + *y };

  if (![main_view isFlipped])
    start_point.y = view_bounds.origin.y + view_bounds.size.height - *y;

  NSPoint window_point = [main_view convertPoint:start_point toView:nil];

  NSRect window_rect = NSMakeRect(window_point.x, window_point.y, 0, 0);
  NSRect screen_rect = [the_window convertRectToScreen:window_rect];

  NSRect main_screen = [[NSScreen mainScreen] frame];
  CGFloat main_screen_top = main_screen.origin.y + main_screen.size.height;

  *x = screen_rect.origin.x;
  *y = main_screen_top - screen_rect.origin.y;
}

IUP_SDK_API void iupdrvClientToScreen(Ihandle* ih, int* x, int* y)
{
  @autoreleasepool {
    cocoaClientToScreen(ih, x, y);
  }
}

IUP_SDK_API int iupdrvBaseSetZorderAttrib(Ihandle* ih, const char* value)
{
  NSView* child_view = iupcocoaCommonBaseLayoutGetChildView(ih);
  if (!child_view) return 0;

  NSView* parent_view = [child_view superview];
  if (!parent_view) return 0;

  if (iupStrEqualNoCase(value, "TOP"))
  {
    [parent_view addSubview:child_view positioned:NSWindowAbove relativeTo:nil];
  }
  else
  {
    [parent_view addSubview:child_view positioned:NSWindowBelow relativeTo:nil];
  }
  return 1;
}

static void cocoaSetVisible(Ihandle* ih, int visible)
{
  id the_object = ih->handle;
  bool is_hidden = !(bool)visible;

  if([the_object isKindOfClass:[NSView class]])
  {
    [(NSView*)the_object setHidden:is_hidden];
  }
  else if([the_object isKindOfClass:[NSViewController class]])
  {
    [[(NSViewController*)the_object view] setHidden:is_hidden];
  }
}

IUP_SDK_API void iupdrvSetVisible(Ihandle* ih, int visible)
{
  @autoreleasepool {
    cocoaSetVisible(ih, visible);
  }
}

static int cocoaIsVisible(Ihandle* ih)
{
  id the_object = ih->handle;
  if([the_object isKindOfClass:[NSWindow class]])
  {
    return [(NSWindow*)ih->handle isVisible];
  }
  else if([the_object isKindOfClass:[NSView class]])
  {
    return [(NSView*)the_object isHidden] ? NO : YES;
  }
  else if([the_object isKindOfClass:[NSViewController class]])
  {
    return [[(NSViewController*)the_object view] isHidden] ? NO : YES;
  }
  else
  {
    return 1;
  }
}

IUP_SDK_API int iupdrvIsVisible(Ihandle* ih)
{
  @autoreleasepool {
    return cocoaIsVisible(ih);
  }
}

static int cocoaIsActive(Ihandle* ih)
{
  char* value = iupAttribGet(ih, "_IUPCOCOA_ACTIVE");
  int result;

  if (value == NULL)
    result = 1;
  else
    result = iupStrBoolean(value);

  return result;
}

IUP_SDK_API int iupdrvIsActive(Ihandle* ih)
{
  @autoreleasepool {
    return cocoaIsActive(ih);
  }
}

static void cocoaSetActive(Ihandle* ih, int enable)
{
  iupAttribSet(ih, "_IUPCOCOA_ACTIVE", iupStrReturnBoolean(enable));

  if (ih->iclass->nativetype == IUP_TYPEDIALOG)
  {
    NSWindow* window = iupcocoaDialogGetWindow(ih);
    if (!window)
    {
        return;
    }

    if (enable)
    {
      [window setIgnoresMouseEvents:NO];
      [NSApp activateIgnoringOtherApps:YES];
      [window makeKeyAndOrderFront:nil];
    }
    else
    {
      [window setIgnoresMouseEvents:YES];
    }
    return;
  }

  id main_view = iupcocoaGetMainView(ih);

  if ([main_view isKindOfClass:[NSImageView class]])
  {
    return;
  }

  if ([main_view respondsToSelector:@selector(setEnabled:)])
  {
    [(NSControl*)main_view setEnabled:(BOOL)enable];
  }
  else
  {
    if([main_view isKindOfClass:[NSView class]])
    {
      [(NSView*)main_view setNeedsDisplay:YES];
    }
  }
}

IUP_SDK_API void iupdrvSetActive(Ihandle* ih, int enable)
{
  @autoreleasepool {
    cocoaSetActive(ih, enable);
  }
}

IUP_SDK_API int iupdrvBaseSetBgColorAttrib(Ihandle* ih, const char* value)
{
  id the_object = ih->handle;

  if([the_object respondsToSelector:@selector(setBackgroundColor:)])
  {
    unsigned char r, g, b;
    if(iupStrToRGB(value, &r, &g, &b))
    {
      CGFloat red = r/255.0;
      CGFloat green = g/255.0;
      CGFloat blue = b/255.0;

      NSColor* the_color = [NSColor colorWithSRGBRed:red green:green blue:blue alpha:1.0];
      [the_object setBackgroundColor:the_color];
    }
    else
    {
      [the_object setBackgroundColor:nil];
    }
    return 1;
  }

  return 0;
}

IUP_SDK_API int iupdrvBaseSetFgColorAttrib(Ihandle* ih, const char* value)
{
  id main_view = iupcocoaGetMainView(ih);
  if (!main_view)
    return 0;

  unsigned char r, g, b;
  if (!iupStrToRGB(value, &r, &g, &b))
    return 0;

  CGFloat red = r/255.0;
  CGFloat green = g/255.0;
  CGFloat blue = b/255.0;
  NSColor* the_color = [NSColor colorWithSRGBRed:red green:green blue:blue alpha:1.0];

  if ([main_view respondsToSelector:@selector(setTextColor:)])
  {
    [main_view setTextColor:the_color];
    return 1;
  }

  if ([main_view isKindOfClass:[NSButton class]])
  {
    NSButton* button = (NSButton*)main_view;
    NSMutableAttributedString* coloredTitle = [[button attributedTitle] mutableCopy];
    NSRange titleRange = NSMakeRange(0, [coloredTitle length]);
    [coloredTitle addAttribute:NSForegroundColorAttributeName value:the_color range:titleRange];
    [button setAttributedTitle:coloredTitle];
    [coloredTitle release];
    return 1;
  }

  if ([main_view respondsToSelector:@selector(setTitleColor:)])
  {
    [main_view setTitleColor:the_color];
    return 1;
  }

  return 0;
}

#ifndef GNUSTEP
static NSCursor* cocoaGetResizeCursor(const char* name)
{
  enum { IUP_FRAME_TOP = 1, IUP_FRAME_LEFT = 2, IUP_FRAME_BOTTOM = 4, IUP_FRAME_RIGHT = 8 };
  enum { IUP_FRAME_INWARD = 1, IUP_FRAME_OUTWARD = 2 };

  SEL frame_sel = NSSelectorFromString(@"frameResizeCursorFromPosition:inDirections:");
  if ([NSCursor respondsToSelector:frame_sel])
  {
    static struct {
      const char* iupname;
      NSUInteger position;
    } frame[] = {
      {"RESIZE_N",  IUP_FRAME_TOP},
      {"RESIZE_S",  IUP_FRAME_BOTTOM},
      {"RESIZE_W",  IUP_FRAME_LEFT},
      {"RESIZE_E",  IUP_FRAME_RIGHT},
      {"RESIZE_NE", IUP_FRAME_TOP | IUP_FRAME_RIGHT},
      {"RESIZE_NW", IUP_FRAME_TOP | IUP_FRAME_LEFT},
      {"RESIZE_SE", IUP_FRAME_BOTTOM | IUP_FRAME_RIGHT},
      {"RESIZE_SW", IUP_FRAME_BOTTOM | IUP_FRAME_LEFT},
    };
    for (int i = 0; i < sizeof(frame)/sizeof(frame[0]); i++)
    {
      if (iupStrEqualNoCase(name, frame[i].iupname))
      {
        NSUInteger position = frame[i].position;
        NSUInteger directions = IUP_FRAME_INWARD | IUP_FRAME_OUTWARD;
        NSMethodSignature* signature = [NSCursor methodSignatureForSelector:frame_sel];
        NSInvocation* invocation = [NSInvocation invocationWithMethodSignature:signature];
        [invocation setTarget:[NSCursor class]];
        [invocation setSelector:frame_sel];
        [invocation setArgument:&position atIndex:2];
        [invocation setArgument:&directions atIndex:3];
        [invocation invoke];
        NSCursor* resize_cursor = nil;
        [invocation getReturnValue:&resize_cursor];
        return resize_cursor;
      }
    }
  }

  SEL row_sel = NSSelectorFromString(@"rowResizeCursor");
  if ((iupStrEqualNoCase(name, "RESIZE_NS") || iupStrEqualNoCase(name, "SPLITTER_HORIZ")) && [NSCursor respondsToSelector:row_sel])
    return [NSCursor performSelector:row_sel];

  SEL column_sel = NSSelectorFromString(@"columnResizeCursor");
  if ((iupStrEqualNoCase(name, "RESIZE_WE") || iupStrEqualNoCase(name, "SPLITTER_VERT")) && [NSCursor respondsToSelector:column_sel])
    return [NSCursor performSelector:column_sel];

  return nil;
}
#endif

static NSCursor* iupCocoaGetCursor(Ihandle* ih, const char* name)
{
  static struct {
    const char* iupname;
    const char* sel_name;
  } table[] = {
    {"ARROW",     "arrowCursor"},
    {"BUSY",      "busyButClickableCursor"}, /* Not part of the API for NSCursor but apps are using it (i.e. Blender) */
    {"CROSS",     "crosshairCursor"},
    {"HAND",      "pointingHandCursor"},
    {"MOVE",      "closedHandCursor"},
    {"RESIZE_N",  "_windowResizeNorthCursor"},
    {"RESIZE_S",  "_windowResizeSouthCursor"},
    {"RESIZE_NS", "resizeUpDownCursor"},
    {"RESIZE_W",  "_windowResizeWestCursor"},
    {"RESIZE_E",  "_windowResizeEastCursor"},
    {"RESIZE_WE", "resizeLeftRightCursor"},
    {"SPLITTER_VERT",  "resizeLeftRightCursor"},
    {"SPLITTER_HORIZ", "resizeUpDownCursor"},
    {"RESIZE_NE", "_windowResizeNorthEastCursor"},
    {"RESIZE_SE", "_windowResizeSouthEastCursor"},
    {"RESIZE_NW", "_windowResizeNorthWestCursor"},
    {"RESIZE_SW", "_windowResizeSouthWestCursor"},
    {"TEXT",      "IBeamCursor"},
    {"HELP",      "contextualMenuCursor"},
    {"IUP",       "contextualMenuCursor"},
    {"NO",        "operationNotAllowedCursor"},
    {"UPARROW",   "arrowCursor"} /* No direct up-arrow cursor */
  };

  if (iupStrEqualNoCase(name, "NONE") || iupStrEqualNoCase(name, "NULL"))
    return nil;

#ifndef GNUSTEP
  {
    NSCursor* cursor = cocoaGetResizeCursor(name);
    if (cursor)
      return cursor;
  }
#endif

  for (int i = 0; i < sizeof(table)/sizeof(table[0]); i++)
  {
    if (iupStrEqualNoCase(name, table[i].iupname))
    {
      SEL syssel = NSSelectorFromString(iupcocoaStrToNSString(table[i].sel_name));
      if ([NSCursor respondsToSelector:syssel])
      {
        return [NSCursor performSelector:syssel];
      }
    }
  }

  return iupImageGetCursor(name);
}

IUP_SDK_API int iupdrvBaseSetCursorAttrib(Ihandle* ih, const char* value)
{
  NSView* main_view = iupcocoaGetMainView(ih);
  if (!main_view) return 0;

  cocoaCursorRemove(ih, main_view);

  NSCursor* cursor = iupCocoaGetCursor(ih, value);
  int hide = iupStrEqualNoCase(value, "NONE") || iupStrEqualNoCase(value, "NULL");
  if (cursor || hide)
  {
    IUPCursorTrackingDelegate* delegate = [[IUPCursorTrackingDelegate alloc] init];
    delegate.cursor = cursor;
    objc_setAssociatedObject(main_view, CURSOR_DELEGATE_ASSOCIATED_OBJ_KEY, delegate, OBJC_ASSOCIATION_RETAIN);
    [delegate release];
    iupAttribSet(ih, "_IUPCOCOA_CURSOR_DELEGATE", (char*)delegate);

    NSTrackingArea* area = [[NSTrackingArea alloc] initWithRect:[main_view bounds]
                                                        options:(NSTrackingMouseEnteredAndExited | NSTrackingActiveInKeyWindow | NSTrackingInVisibleRect)
                                                          owner:delegate
                                                       userInfo:nil];
    [main_view addTrackingArea:area];

    /* the view retains the tracking area */
    iupAttribSet(ih, "_IUPCOCOA_TRACKINGAREA", (char*)area);
    [area release];

    NSWindow* window = [main_view window];
    if (window)
    {
      NSPoint point = [main_view convertPoint:[window mouseLocationOutsideOfEventStream] fromView:nil];
      if (NSPointInRect(point, [main_view bounds]))
        [delegate mouseEntered:nil];
    }
  }

  return 1;
}

static int cocoaGetScrollbarSize(void)
{
#ifdef GNUSTEP
  return (int)[NSScroller scrollerWidth];
#else
  return [NSScroller scrollerWidthForControlSize:NSControlSizeRegular scrollerStyle:NSScrollerStyleLegacy];
#endif
}

IUP_SDK_API int iupdrvGetScrollbarSize(void)
{
  @autoreleasepool {
    return cocoaGetScrollbarSize();
  }
}

IUP_DRV_API void iupcocoaReloadTableView(NSTableView* tableView)
{
  [tableView reloadData];

#ifdef GNUSTEP
  for (NSView* row_view in [NSArray arrayWithArray:[tableView subviews]])
    [row_view removeFromSuperview];
#endif
}

#ifdef GNUSTEP
IUP_DRV_API void iupcocoaGnustepConfigureTableView(NSTableView* tableView)
{
  [tableView setDrawsGrid:NO];
  [tableView setAutoresizesAllColumnsToFit:YES];
}

IUP_DRV_API int iupcocoaGnustepIntrinsicHeight(NSControl* control, int minimum)
{
  NSSize intrinsic = [control intrinsicContentSize];
  int h = (int)lroundf(intrinsic.height);
  if (h <= 0)
  {
    [control sizeToFit];
    h = (int)lroundf([control frame].size.height);
  }
  if (h <= 0)
  {
    NSFont* f = [control font];
    if (!f) f = [NSFont systemFontOfSize:0];
    h = (int)ceil([f ascender] - [f descender] + [f leading]) + 8;
  }
  if (h < minimum) h = minimum;
  return h;
}

IUP_DRV_API void iupcocoaGnustepFillCellRect(NSView* cellView, NSRect dirtyRect, NSColor* customBackgroundColor)
{
  NSTableRowView* rowView = nil;
  NSTableView* tableView = nil;
  if ([[cellView superview] isKindOfClass:[NSTableRowView class]])
  {
    rowView = (NSTableRowView*)[cellView superview];
    if ([[rowView superview] isKindOfClass:[NSTableView class]])
      tableView = (NSTableView*)[rowView superview];
  }
  NSColor* fill = nil;
  NSInteger row = tableView ? [tableView rowForView:cellView] : -1;
  BOOL selected = (row >= 0) ? [tableView isRowSelected:row] : (rowView && [rowView isSelected]);
  if (selected)
    fill = [NSColor selectedControlColor];
  else if (customBackgroundColor)
    fill = customBackgroundColor;
  else if (row >= 0 && [tableView usesAlternatingRowBackgroundColors])
  {
    NSArray* alt = [NSColor controlAlternatingRowBackgroundColors];
    if ([alt count] > 0) fill = [alt objectAtIndex:(row % [alt count])];
  }
  if (!fill && tableView) fill = [tableView backgroundColor];
  if (!fill) fill = [NSColor controlBackgroundColor];
  [fill setFill];
  NSRectFill(dirtyRect);
}
#endif

static void cocoaSetAccessibleTitle(Ihandle* ih, const char* title)
{
  id the_object = iupcocoaGetMainView(ih);
  if([the_object respondsToSelector:@selector(setAccessibilityLabel:)])
  {
    if(!title)
    {
      [the_object setAccessibilityLabel:nil];
    }
    else
    {
      NSString* ns_title = iupcocoaStrToNSString(title);
      [the_object setAccessibilityLabel:ns_title];
    }
  }
}

IUP_SDK_API void iupdrvSetAccessibleTitle(Ihandle* ih, const char* title)
{
  @autoreleasepool {
    cocoaSetAccessibleTitle(ih, title);
  }
}

static void cocoaSetAccessibleDescription(Ihandle* ih, const char* description)
{
  id the_object = iupcocoaGetMainView(ih);
  if([the_object respondsToSelector:@selector(setAccessibilityHelp:)])
    [the_object setAccessibilityHelp:description ? iupcocoaStrToNSString(description) : nil];
}

IUP_SDK_API void iupdrvSetAccessibleDescription(Ihandle* ih, const char* description)
{
  @autoreleasepool {
    cocoaSetAccessibleDescription(ih, description);
  }
}

IUP_SDK_API void iupdrvBaseRegisterCommonAttrib(Iclass* ic)
{
}

IUP_SDK_API void iupdrvBaseRegisterVisualAttrib(Iclass* ic)
{
  iupClassRegisterAttribute(ic, "TIPICON", NULL, NULL, NULL, NULL, IUPAF_NOT_SUPPORTED|IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "CONTROLSIZE", NULL, NULL, IUPAF_SAMEASSYSTEM, "REGULAR", IUPAF_NOT_MAPPED|IUPAF_DEFAULT);
}

IUP_DRV_API NSMutableAttributedString* iupcocoaBuildMarkupAttributedString(Ihandle* ih, const char* value)
{
  ImarkupData* data = iupMarkupParse(value);
  if (!data)
    return nil;

  NSMutableAttributedString* result = [[NSMutableAttributedString alloc] init];
  IupCocoaFont* iup_font = iupcocoaGetFont(ih);
  NSFont* base_font = [iup_font nativeFont];
  CGFloat base_size = base_font ? [base_font pointSize] : [NSFont systemFontSize];

  for (int i = 0; i < data->count; i++)
  {
    ImarkupRun* run = &data->runs[i];
    NSString* text = iupcocoaStrToNSString(run->text);
    NSMutableDictionary* attrs = [NSMutableDictionary dictionary];

    CGFloat font_size = base_size;
    if (run->font_size)
      font_size = (CGFloat)run->font_size;
    else if (run->big || run->small_size)
    {
      int net = run->big - run->small_size;
      int j;
      for (j = 0; j < net; j++) font_size *= 1.2;
      for (j = 0; j > net; j--) font_size *= 0.83;
    }

    NSString* family = run->font_family
      ? iupcocoaStrToNSString(run->font_family)
      : (base_font ? [base_font familyName] : nil);

    NSFontTraitMask traits = 0;
    if (run->bold || run->font_weight >= 700)
      traits |= NSBoldFontMask;
    if (run->italic || run->font_style == 1 || run->font_style == 2)
      traits |= NSItalicFontMask;

    NSFont* font = nil;
    if (family)
      font = [[NSFontManager sharedFontManager] fontWithFamily:family traits:traits weight:5 size:font_size];
    if (!font)
      font = [NSFont systemFontOfSize:font_size];
    if (font)
      [attrs setObject:font forKey:NSFontAttributeName];

    if (run->fg_color)
    {
      unsigned char r, g, b;
      if (iupStrToRGB(run->fg_color, &r, &g, &b))
      {
        NSColor* color = [NSColor colorWithSRGBRed:r/255.0 green:g/255.0 blue:b/255.0 alpha:1.0];
        [attrs setObject:color forKey:NSForegroundColorAttributeName];
      }
    }

    if (run->bg_color)
    {
      unsigned char r, g, b;
      if (iupStrToRGB(run->bg_color, &r, &g, &b))
      {
        NSColor* color = [NSColor colorWithSRGBRed:r/255.0 green:g/255.0 blue:b/255.0 alpha:1.0];
        [attrs setObject:color forKey:NSBackgroundColorAttributeName];
      }
    }

    if (run->underline)
      [attrs setObject:@(NSUnderlineStyleSingle) forKey:NSUnderlineStyleAttributeName];

    if (run->strikethrough)
      [attrs setObject:@(NSUnderlineStyleSingle) forKey:NSStrikethroughStyleAttributeName];

    if (run->superscript)
      [attrs setObject:@(1) forKey:NSSuperscriptAttributeName];
    else if (run->subscript)
      [attrs setObject:@(-1) forKey:NSSuperscriptAttributeName];

    NSAttributedString* run_str = [[NSAttributedString alloc] initWithString:text attributes:attrs];
    [result appendAttributedString:run_str];
    [run_str release];
  }

  iupMarkupFree(data);
  return result;
}

static NSEvent* g_iupcocoa_pending_mousedown = nil;
static NSMutableArray<NSEvent*>* g_iupcocoa_pending_drag = nil;

static NSPoint iupcocoaQuartzToCocoaScreen(int x, int y)
{
  CGFloat primary_h = NSMaxY([[[NSScreen screens] firstObject] frame]);
  return NSMakePoint(x, primary_h - y);
}

static NSWindow* iupcocoaFindWindowAtScreenPoint(NSPoint screen_pt)
{
  for (NSWindow* win in [NSApp orderedWindows])
  {
    if (![win isVisible]) continue;
    if (NSPointInRect(screen_pt, [win frame]))
      return win;
  }
  return nil;
}

static void cocoaSendKey(int key, int press)
{
  unsigned int maccode, state;
  iupdrvKeyEncode(key, &maccode, &state);
  int base = iup_XkeyBase(key);
  int unicode = base >= 0xA0 && base <= 0x10FFFF && (base < 0xFF00 || base > 0xFFFF);
  if (maccode == IUPCOCOA_NOKEYCODE && !unicode) return;

  NSWindow* win = [NSApp keyWindow];
  if (!win) win = [NSApp mainWindow];
  if (!win) return;

  NSTimeInterval ts = [[NSProcessInfo processInfo] systemUptime];
  NSEventModifierFlags mods = (NSEventModifierFlags)state;
  NSInteger win_num = [win windowNumber];
  NSString* text = @"";
  if (unicode && base > 0xFFFF)
  {
    unichar pair[2];
    pair[0] = (unichar)(0xD800 + ((base - 0x10000) >> 10));
    pair[1] = (unichar)(0xDC00 + ((base - 0x10000) & 0x3FF));
    text = [NSString stringWithCharacters:pair length:2];
  }
  else if (unicode || iup_isprint(base))
  {
    unichar c = (unichar)base;
    text = [NSString stringWithCharacters:&c length:1];
  }

  if (press & 0x01)
  {
    NSEvent* ev = [NSEvent keyEventWithType:NSEventTypeKeyDown location:NSZeroPoint
                              modifierFlags:mods timestamp:ts windowNumber:win_num context:nil
                                 characters:text charactersIgnoringModifiers:text
                                  isARepeat:NO keyCode:(unsigned short)maccode];
    if (ev) [NSApp postEvent:ev atStart:NO];
  }
  if (press & 0x02)
  {
    NSEvent* ev = [NSEvent keyEventWithType:NSEventTypeKeyUp location:NSZeroPoint
                              modifierFlags:mods timestamp:ts windowNumber:win_num context:nil
                                 characters:text charactersIgnoringModifiers:text
                                  isARepeat:NO keyCode:(unsigned short)maccode];
    if (ev) [NSApp postEvent:ev atStart:NO];
  }
}

IUP_SDK_API void iupdrvSendKey(int key, int press)
{
  @autoreleasepool {
    cocoaSendKey(key, press);
  }
}

static void cocoaSendMouse(int x, int y, int bt, int status)
{
  iupdrvWarpPointer(x, y);

  NSPoint screen_pt = iupcocoaQuartzToCocoaScreen(x, y);
  NSWindow* win = iupcocoaFindWindowAtScreenPoint(screen_pt);
  if (!win) return;

  NSPoint local_pt;
#ifndef GNUSTEP
  if ([win respondsToSelector:@selector(convertPointFromScreen:)])
    local_pt = [win convertPointFromScreen:screen_pt];
  else
#endif
    local_pt = [win convertRectFromScreen:NSMakeRect(screen_pt.x, screen_pt.y, 0, 0)].origin;

  NSTimeInterval ts = [[NSProcessInfo processInfo] systemUptime];
  NSInteger win_num = [win windowNumber];

  if (bt == 'W')
  {
#ifndef GNUSTEP
    CGEventRef wheel = CGEventCreateScrollWheelEvent(NULL, kCGScrollEventUnitLine, 1, status);
    if (wheel)
    {
      NSEvent* ev = [NSEvent eventWithCGEvent:wheel];
      if (ev) [NSApp postEvent:ev atStart:NO];
      CFRelease(wheel);
    }
#endif
    return;
  }

  if (status == -1)
  {
    NSEventType move_type = NSEventTypeMouseMoved;
    int drag_click_count = 0;
    switch (bt)
    {
      case IUP_BUTTON1: move_type = NSEventTypeLeftMouseDragged;  drag_click_count = 1; break;
      case IUP_BUTTON2: move_type = NSEventTypeOtherMouseDragged; drag_click_count = 1; break;
      case IUP_BUTTON3: move_type = NSEventTypeRightMouseDragged; drag_click_count = 1; break;
    }
    NSEvent* ev = [NSEvent mouseEventWithType:move_type location:local_pt
                                modifierFlags:0 timestamp:ts windowNumber:win_num context:nil
                                  eventNumber:0 clickCount:drag_click_count pressure:(bt=='0'?0:1.0f)];
    if (!ev) return;
    if (g_iupcocoa_pending_drag && bt != '0')
      [g_iupcocoa_pending_drag addObject:ev];
    else
      [NSApp postEvent:ev atStart:NO];
    return;
  }

  NSEventType type;
  int click_count = 1;
  switch (bt)
  {
    case IUP_BUTTON1:
      type = (status == 0) ? NSEventTypeLeftMouseUp  : NSEventTypeLeftMouseDown;  break;
    case IUP_BUTTON2:
      type = (status == 0) ? NSEventTypeOtherMouseUp : NSEventTypeOtherMouseDown; break;
    case IUP_BUTTON3:
      type = (status == 0) ? NSEventTypeRightMouseUp : NSEventTypeRightMouseDown; break;
    default: return;
  }
  if (status == 2) click_count = 2;

  NSEvent* ev = [NSEvent mouseEventWithType:type location:local_pt modifierFlags:0
                                  timestamp:ts windowNumber:win_num context:nil
                                eventNumber:0 clickCount:click_count
                                   pressure:(status == 0 ? 0 : 1.0f)];
  if (!ev) return;

  if (status == 1 || status == 2)
  {
    [g_iupcocoa_pending_mousedown release];
    g_iupcocoa_pending_mousedown = [ev retain];
    [g_iupcocoa_pending_drag release];
    g_iupcocoa_pending_drag = [[NSMutableArray alloc] init];
    if (status == 2)
    {
      NSEvent* up_ev = [NSEvent mouseEventWithType:(bt==IUP_BUTTON1?NSEventTypeLeftMouseUp:bt==IUP_BUTTON2?NSEventTypeOtherMouseUp:NSEventTypeRightMouseUp)
                                          location:local_pt modifierFlags:0 timestamp:ts windowNumber:win_num
                                           context:nil eventNumber:0 clickCount:click_count pressure:0];
      if (up_ev) [g_iupcocoa_pending_drag addObject:up_ev];
      for (NSEvent* e in g_iupcocoa_pending_drag) [NSApp postEvent:e atStart:NO];
      [NSApp sendEvent:g_iupcocoa_pending_mousedown];
      [g_iupcocoa_pending_mousedown release];
      g_iupcocoa_pending_mousedown = nil;
      [g_iupcocoa_pending_drag release];
      g_iupcocoa_pending_drag = nil;
    }
  }
  else if (g_iupcocoa_pending_mousedown)
  {
    [g_iupcocoa_pending_drag addObject:ev];
    for (NSEvent* e in g_iupcocoa_pending_drag) [NSApp postEvent:e atStart:NO];
    [NSApp sendEvent:g_iupcocoa_pending_mousedown];
    [g_iupcocoa_pending_mousedown release];
    g_iupcocoa_pending_mousedown = nil;
    [g_iupcocoa_pending_drag release];
    g_iupcocoa_pending_drag = nil;
  }
  else
  {
    [NSApp postEvent:ev atStart:NO];
  }
}

IUP_SDK_API void iupdrvSendMouse(int x, int y, int bt, int status)
{
  @autoreleasepool {
    cocoaSendMouse(x, y, bt, status);
  }
}

IUP_SDK_API void iupdrvSleep(int time)
{
  usleep(time * 1000);
}

IUP_SDK_API unsigned int iupdrvGetTickCount(void)
{
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (unsigned int)((unsigned long long)ts.tv_sec * 1000 + (unsigned long long)ts.tv_nsec / 1000000);
}

static void cocoaWarpPointer(int x, int y)
{
#ifndef GNUSTEP
  CGPoint point = CGPointMake(x, y);
  CGWarpMouseCursorPosition(point);
  CGAssociateMouseAndMouseCursorPosition(true);
#else
  (void)x;
  (void)y;
#endif
}

IUP_SDK_API void iupdrvWarpPointer(int x, int y)
{
  iupdrvAddScreenOffset(&x, &y, 1);
  @autoreleasepool {
    cocoaWarpPointer(x, y);
  }
}

IUP_DRV_API void iupcocoaCommonBaseSetContextMenuForWidget(Ihandle* ih, id widget_to_attach_menu_to, Ihandle* menu_ih)
{
  /* separates "never set" from "set to nil" in the delegate methods */
  iupAttribSet(ih, "_IUPCOCOA_CONTEXTMENU_SET", "1");
  iupAttribSet(ih, "_COCOA_CONTEXT_MENU_IH", (const char*)menu_ih);

  if (NULL == menu_ih)
  {
    if ([widget_to_attach_menu_to respondsToSelector:@selector(setMenu:)])
    {
      [widget_to_attach_menu_to setMenu:nil];
    }
    return;
  }

  if (NULL == menu_ih->handle)
  {
    IupMap(menu_ih);
  }

  if (menu_ih->iclass->nativetype != IUP_TYPEMENU || ![(id)menu_ih->handle isKindOfClass:[NSMenu class]])
  {
    return;
  }

  if ([widget_to_attach_menu_to respondsToSelector:@selector(setMenu:)])
    [widget_to_attach_menu_to setMenu:(NSMenu*)menu_ih->handle];
}

IUP_DRV_API int iupcocoaCommonBaseIupButtonForCocoaButton(NSInteger which_cocoa_button)
{
#ifdef GNUSTEP
  /* GNUstep-back follows X11: 1=left, 2=middle, 3=right, 4 to 7=wheel, 8/9=back/forward. */
  if(1 == which_cocoa_button) return IUP_BUTTON1;
  if(2 == which_cocoa_button) return IUP_BUTTON2;
  if(3 == which_cocoa_button) return IUP_BUTTON3;
  if(8 == which_cocoa_button) return IUP_BUTTON4;
  if(9 == which_cocoa_button) return IUP_BUTTON5;
#else
  if(0 == which_cocoa_button) return IUP_BUTTON1;
  if(1 == which_cocoa_button) return IUP_BUTTON3;
  if(2 == which_cocoa_button) return IUP_BUTTON2;
  if(3 == which_cocoa_button) return IUP_BUTTON4;
  if(4 == which_cocoa_button) return IUP_BUTTON5;
#endif
  return (int)(which_cocoa_button + '0');
}

IUP_DRV_API bool iupcocoaCommonBaseHandleMouseButtonCallback(Ihandle* ih, NSEvent* the_event, NSView* represented_view, bool is_pressed)
{
  IFniiiis callback_function;
  bool caller_should_propagate = true;

  if (!iupdrvIsActive(ih))
    return false;

  callback_function = (IFniiiis)IupGetCallback(ih, "BUTTON_CB");
  if(callback_function)
  {
    NSPoint the_point = [the_event locationInWindow];
    NSPoint converted_point = [represented_view convertPoint:the_point fromView:nil];
    CGFloat final_y = converted_point.y;

    if(![represented_view isFlipped])
    {
      NSRect view_bounds = [represented_view bounds];
      final_y = view_bounds.size.height - converted_point.y;
    }

    NSInteger which_cocoa_button = [the_event buttonNumber];
    char mod_status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;
    iupcocoaButtonKeySetStatus(the_event, mod_status);

    if([the_event modifierFlags] & NSEventModifierFlagControl && 0 == which_cocoa_button)
    {
      which_cocoa_button = 1; /* Ctrl-Left-click becomes a right-click */
    }

    int which_iup_button = iupcocoaCommonBaseIupButtonForCocoaButton(which_cocoa_button);

    int callback_result = callback_function(ih, which_iup_button, is_pressed, iupROUND(converted_point.x), iupROUND(final_y), mod_status);
    if(IUP_CLOSE == callback_result)
    {
      IupExitLoop();
      caller_should_propagate = false;
    }
    else if(IUP_IGNORE == callback_result)
    {
      caller_should_propagate = false;
    }
    else if(IUP_CONTINUE == callback_result)
    {
      caller_should_propagate = true;
    }
    else
    {
      caller_should_propagate = false;
    }

    /* a modal run inside the callback queues mouse-up events that must be discarded */
    if(is_pressed)
    {
      NSUInteger mask;
      switch(which_cocoa_button)
      {
        case 0:  mask = NSEventMaskLeftMouseUp; break;
        case 1:  mask = NSEventMaskRightMouseUp; break;
        default: mask = NSEventMaskOtherMouseUp; break;
      }
      [NSApp discardEventsMatchingMask:mask beforeEvent:nil];
    }
  }
  else
  {
    caller_should_propagate = true;
  }
  return !caller_should_propagate;
}

/* IUP_DEFAULT lets the widget handle selection normally, IUP_IGNORE consumes the event */
IUP_DRV_API BOOL iupcocoaCommonBaseHandleControlMouseButton(Ihandle* ih, NSEvent* the_event, NSView* represented_view, bool is_pressed)
{
  IFniiiis cb = (IFniiiis)IupGetCallback(ih, "BUTTON_CB");
  if (!cb)
    return YES;

  NSPoint the_point = [the_event locationInWindow];
  NSPoint converted_point = [represented_view convertPoint:the_point fromView:nil];
  CGFloat final_y = converted_point.y;

  if (![represented_view isFlipped])
  {
    NSRect view_bounds = [represented_view bounds];
    final_y = view_bounds.size.height - converted_point.y;
  }

  NSInteger which_cocoa_button = [the_event buttonNumber];
  char mod_status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;
  iupcocoaButtonKeySetStatus(the_event, mod_status);

  if ([the_event modifierFlags] & NSEventModifierFlagControl && 0 == which_cocoa_button)
    which_cocoa_button = 1;

  int which_iup_button = iupcocoaCommonBaseIupButtonForCocoaButton(which_cocoa_button);

  int ret = cb(ih, which_iup_button, is_pressed, iupROUND(converted_point.x), iupROUND(final_y), mod_status);
  if (ret == IUP_CLOSE)
  {
    IupExitLoop();
    return NO;
  }
  else if (ret == IUP_IGNORE)
    return NO;

  return YES;
}

IUP_DRV_API void iupcocoaCommonBaseUpdateMotionArea(NSView* view)
{
  for (NSTrackingArea* area in [view trackingAreas])
  {
    if ([area owner] == view && [[area userInfo] objectForKey:@"IupMotion"])
      [view removeTrackingArea:area];
  }

  NSTrackingArea* tracking_area = [[NSTrackingArea alloc] initWithRect:[view bounds]
                                                               options:(NSTrackingMouseMoved | NSTrackingActiveInKeyWindow | NSTrackingInVisibleRect)
                                                                 owner:view
                                                              userInfo:[NSDictionary dictionaryWithObject:@YES forKey:@"IupMotion"]];
  [view addTrackingArea:tracking_area];
  [tracking_area release];
}

IUP_DRV_API bool iupcocoaCommonBaseHandleMouseMotionCallback(Ihandle* ih, NSEvent* the_event, NSView* represented_view)
{
  bool caller_should_propagate = true;
  IFniis callback_function;

  if (!iupdrvIsActive(ih))
    return false;

  callback_function = (IFniis)IupGetCallback(ih, "MOTION_CB");
  if(callback_function)
  {
    NSPoint the_point = [the_event locationInWindow];
    NSPoint converted_point = [represented_view convertPoint:the_point fromView:nil];
    CGFloat final_y = converted_point.y;

    if(![represented_view isFlipped])
    {
      NSRect view_bounds = [represented_view bounds];
      final_y = view_bounds.size.height - converted_point.y;
    }

    char mod_status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;
    iupcocoaButtonKeySetStatus(the_event, mod_status);

    callback_function(ih,  iupROUND(converted_point.x), iupROUND(final_y), mod_status);
  }
  return !caller_should_propagate;
}

IUP_DRV_API bool iupcocoaCommonBaseScrollWheelCallback(Ihandle* ih, NSEvent* the_event, NSView* represented_view, const char* name, CGFloat delta)
{
  IFnfiis callback_function;
  bool caller_should_propagate = true;

  callback_function = (IFnfiis)IupGetCallback(ih, name);
  if(callback_function)
  {
    NSPoint the_point = [the_event locationInWindow];
    NSPoint converted_point = [represented_view convertPoint:the_point fromView:nil];
    CGFloat final_y = converted_point.y;

    if(![represented_view isFlipped])
    {
      NSRect view_bounds = [represented_view bounds];
      final_y = view_bounds.size.height - converted_point.y;
    }

    char mod_status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;
    iupcocoaButtonKeySetStatus(the_event, mod_status);

    int callback_result = callback_function(ih, delta, iupROUND(converted_point.x), iupROUND(final_y), mod_status);
    if(IUP_CLOSE == callback_result)
    {
      IupExitLoop();
      caller_should_propagate = false;
    }
    else if(IUP_IGNORE == callback_result)
    {
      caller_should_propagate = false;
    }
  }
  return !caller_should_propagate;
}

IUP_DRV_API char* iupcocoaCommonBaseGetContextMenuAttrib(Ihandle* ih)
{
  return iupAttribGet(ih, "_COCOA_CONTEXT_MENU_IH");
}

IUP_DRV_API void iupcocoaCommonBaseDestroyContextMenu(Ihandle* ih)
{
  Ihandle* menu_ih = (Ihandle*)iupAttribGet(ih, "_COCOA_CONTEXT_MENU_IH");
  if (!menu_ih)
    return;

  iupAttribSet(ih, "_COCOA_CONTEXT_MENU_IH", NULL);
  iupAttribSet(ih, "_IUPCOCOA_CONTEXTMENU_SET", NULL);
  iupAttribSet(ih, "CONTEXTMENU", NULL);
  IupDestroy(menu_ih);
}


IUP_DRV_API NSWindow* iupcocoaDialogGetWindow(Ihandle* ih)
{
  if (!ih || !ih->handle) return nil;
  id root_object = (id)ih->handle;
  if ([root_object isKindOfClass:[NSWindow class]])
  {
    return (NSWindow*)root_object;
  }
  return nil;
}

