/** \file
 * \brief TabBar
 *
 * Custom IupCocoaTabBarView implementation.
 *
 * Based on ENTabBarView created by Aaron Elkins.
 * ENTabBarView is released under MIT license.
 */

#include "IupCocoaTabBarView.h"
#include "iup.h"
#include "iupcocoa_drv.h"
#include "iup_globalattrib.h"

@interface IupCocoaTabAccessibilityElement : NSAccessibilityElement
@property(nonatomic, assign) IupCocoaTabCell* cell;
@end

@implementation IupCocoaTabAccessibilityElement
@synthesize cell;

- (NSString*)accessibilityLabel
{
  return [cell title];
}

- (id)accessibilityValue
{
  return @([cell isActived] ? 1 : 0);
}

- (NSRect)accessibilityFrameInParentSpace
{
  return [cell frame];
}

- (BOOL)accessibilityPerformPress
{
  [cell setAsActiveTab];
  return YES;
}
@end

static BOOL iupCocoaTabsLiquidGlass(void)
{
#ifdef GNUSTEP
  return NO;
#else
  return [[NSProcessInfo processInfo] operatingSystemVersion].majorVersion >= 26;
#endif
}

static NSColor* iupCocoaTabTrackColor(void)
{
  NSColor* label = [[NSColor labelColor] colorUsingColorSpace:[NSColorSpace genericRGBColorSpace]];
  return [label colorWithAlphaComponent:0.1];
}

static NSImage* iupCocoaTintedSymbol(NSString* symbol_name, NSColor* tint_color)
{
#ifdef GNUSTEP
  return nil;
#else
  NSOperatingSystemVersion version = [[NSProcessInfo processInfo] operatingSystemVersion];
  if (version.majorVersion < 11)
    return nil;

  NSImage* base = [NSImage imageWithSystemSymbolName:symbol_name accessibilityDescription:nil];
  if (!base)
    return nil;

  NSImage* tinted = [[base copy] autorelease];
  [tinted lockFocus];
  [tint_color set];
  NSRect bounds = NSZeroRect;
  bounds.size = [tinted size];
  NSRectFillUsingOperation(bounds, NSCompositingOperationSourceAtop);
  [tinted unlockFocus];
  [tinted setTemplate:NO];
  return tinted;
#endif
}

@implementation IupCocoaTabBarView (Expose)
- (CGFloat)naturalWidthOfTabAtIndex:(NSUInteger)index
{
  IupCocoaTabCell* tab = [tabs objectAtIndex:index];
  CGFloat width = 0;

  if ([tab titleAttributedString])
    width = [[tab titleAttributedString] size].width;
  else if ([tab title])
    width = [[tab title] sizeWithAttributes:@{NSFontAttributeName: (tabFont ? tabFont : [NSFont systemFontOfSize:0])}].width;

  if ([tab image])
    width += [[tab image] size].width + 4;

  width += 2 * kTabCellPadding;

  if ([tab hasCloseButton])
    width += kTabCloseButtonArea;

  if (width < kMinTabCellWidth)
    width = kMinTabCellWidth;
  if (width > kMaxTabCellWidth)
    width = kMaxTabCellWidth;

  return ceil(width);
}

- (CGFloat)totalWidthOfTabs
{
  CGFloat total = 0;
  NSUInteger i;

  for (i = 0; i < [tabs count]; i++)
    total += [self naturalWidthOfTabAtIndex:i];

  return total;
}

- (CGFloat)availableTabWidth
{
  CGFloat tabListWidth = self.allowsTabListMenu ? kWidthOfTabList : 0;
  return [self frame].size.width - tabListWidth - kTabBarSidePadding;
}

- (CGFloat)layoutWidthOfTabAtIndex:(NSUInteger)index naturalTotal:(CGFloat)total available:(CGFloat)available
{
  CGFloat natural = [self naturalWidthOfTabAtIndex:index];

  if (total <= available || total <= 0)
    return natural;

  return MAX(floor(natural * available / total), MIN(natural, kMinOverflowTabWidth));
}

- (CGFloat)totalLayoutWidthOfTabs
{
  CGFloat natural_total = [self totalWidthOfTabs];
  CGFloat available = [self availableTabWidth];
  CGFloat total = 0;
  NSUInteger i;

  for (i = 0; i < [tabs count]; i++)
    total += [self layoutWidthOfTabAtIndex:i naturalTotal:natural_total available:available];

  return total;
}

- (BOOL)isOverflowing
{
  return self.orientation == IupCocoaTabBarHorizontal && [self totalLayoutWidthOfTabs] > [self availableTabWidth];
}

- (NSRect)rectForScrollArrows
{
  CGFloat y = (self.tabPosition == IupCocoaTabPositionBottom) ? [self frame].size.height - kTabCellHeight : 0;
  return NSMakeRect([self frame].size.width - kScrollArrowsWidth, y, kScrollArrowsWidth, kTabCellHeight);
}

- (CGFloat)visibleTabWidth
{
  return [self availableTabWidth] - kScrollArrowsWidth;
}

- (NSRect)visibleTabArea
{
  NSRect area = [self bounds];
  if ([self isOverflowing])
  {
    CGFloat tabListWidth = self.allowsTabListMenu ? kWidthOfTabList : 0;
    area = NSMakeRect(tabListWidth, 0, NSWidth(area) - tabListWidth - kScrollArrowsWidth, NSHeight(area));
  }
  return area;
}

- (void)clampScrollOffset
{
  CGFloat minimum;

  if (![self isOverflowing])
  {
    scrollOffset = 0;
    return;
  }

  minimum = [self visibleTabWidth] - [self totalLayoutWidthOfTabs];
  if (scrollOffset < minimum)
    scrollOffset = minimum;
  if (scrollOffset > 0)
    scrollOffset = 0;
}

- (void)scrollTabIntoView:(IupCocoaTabCell*)tab
{
  NSUInteger index = [tabs indexOfObject:tab];
  CGFloat start = 0, end;
  NSUInteger i;

  if (index == NSNotFound || ![self isOverflowing])
  {
    [self clampScrollOffset];
    return;
  }

  CGFloat natural_total = [self totalWidthOfTabs];
  CGFloat available = [self availableTabWidth];
  for (i = 0; i < index; i++)
    start += [self layoutWidthOfTabAtIndex:i naturalTotal:natural_total available:available];
  end = start + [self layoutWidthOfTabAtIndex:index naturalTotal:natural_total available:available];

  if (start + scrollOffset < 0)
    scrollOffset = -start;
  else if (end + scrollOffset > [self visibleTabWidth])
    scrollOffset = [self visibleTabWidth] - end;

  [self clampScrollOffset];
}

- (void)scrollTabsBy:(CGFloat)delta
{
  NSUInteger i;

  scrollOffset += delta;
  [self clampScrollOffset];

  for (i = 0; i < [tabs count]; i++)
  {
    [[tabs objectAtIndex:i] setIsHovered:NO];
    [[tabs objectAtIndex:i] setCanDrawCloseButton:NO];
  }
  [self redraw];
}

  - (NSRect)tabRectFromIndex:(NSUInteger)index
{
  if (self.orientation == IupCocoaTabBarHorizontal)
  {
    NSUInteger tabListWidth = self.allowsTabListMenu ? kWidthOfTabList : 0;
    CGFloat leftPadding = 4;
    CGFloat available = [self availableTabWidth];
    CGFloat natural_total = [self totalWidthOfTabs];
    CGFloat total = 0;
    CGFloat x = tabListWidth + leftPadding;
    CGFloat y = 0;
    CGFloat width = 0;
    NSUInteger i;

    for (i = 0; i < [tabs count]; i++)
    {
      CGFloat w = [self layoutWidthOfTabAtIndex:i naturalTotal:natural_total available:available];
      if (i < index)
        x += w;
      else if (i == index)
        width = w;
      total += w;
    }

    if (total > available)
      x += scrollOffset;

    if (self.tabPosition == IupCocoaTabPositionBottom)
    {
      y = [self frame].size.height - kTabCellHeight;
    }

    NSRect rect = NSMakeRect(x, y, width, kTabCellHeight);
    return rect;
  }
  else
  {
    NSUInteger tabListHeight = self.allowsTabListMenu ? kHeightOfTabList : 0;
    CGFloat viewHeight = [self frame].size.height;
    CGFloat availableHeight = viewHeight - tabListHeight;

    CGFloat preferredTabHeight = (self.textOrientation == IupCocoaTabTextVertical) ? kMinTabCellWidth : kTabCellHeight;

    CGFloat tabHeight = preferredTabHeight;
    if ([tabs count] > 0)
    {
      CGFloat totalNeeded = [tabs count] * preferredTabHeight;
      if (totalNeeded > availableHeight)
      {
        tabHeight = availableHeight / [tabs count];
      }
    }

    CGFloat x = 0;
    /* Since the view is NOT flipped, y=0 is at the bottom. */
    CGFloat y = viewHeight - tabListHeight - ((index + 1) * tabHeight);
    CGFloat width = [self frame].size.width;
    CGFloat height = tabHeight;

    NSRect rect = NSMakeRect(x, y, width, height);
    return rect;
  }
}

- (NSRect)rectForTabListControl
{
  if (!self.allowsTabListMenu)
  {
    return NSZeroRect;
  }

  NSRect rect;
  if (self.orientation == IupCocoaTabBarHorizontal)
  {
    rect = NSMakeRect(0, 0, kWidthOfTabList, kHeightOfTabList);
    rect = CGRectInset(rect, 6, 10);
  }
  else
  {
    rect = NSMakeRect(0, 0, [self frame].size.width, kHeightOfTabList);
    rect = CGRectInset(rect, 10, 6);
  }
  return rect;
}

- (BOOL)isBlankAreaOfTabBarViewInPoint:(NSPoint)p
{
  if (self.allowsTabListMenu)
  {
    NSRect rect = [self rectForTabListControl];
    if (NSPointInRect(p, rect))
    {
      return NO;
    }
  }

  NSUInteger index = 0;
  for (index = 0; index < [tabs count]; ++index)
  {
    IupCocoaTabCell* tab = [tabs objectAtIndex:index];
    NSRect rect = [tab frame];
    if (NSPointInRect(p, rect))
    {
      return NO;
    }
  }

  return YES;
}

- (NSMenu*)tabsMenu
{
  [menu release];
  menu = [[NSMenu alloc] initWithTitle:@"Contextual Menu"];
  NSUInteger index = 0;
  for (index = 0; index < [tabs count]; index++)
  {
    IupCocoaTabCell* tab = [tabs objectAtIndex:index];
    [menu insertItemWithTitle:[tab title] action:@selector(popupMenuDidChoosed:) keyEquivalent:@"" atIndex:index];
  }
  return menu;
}

- (void)popupMenuDidChoosed:(NSMenuItem*)item
{
  NSUInteger index = [menu indexOfItem:item];
  if (index != -1)
  {
    IupCocoaTabCell* tab = [tabs objectAtIndex:index];
    NSRect tabRect = [tab frame];
    NSRect tabBarViewRect = [self bounds];
    if (!CGRectContainsRect(tabBarViewRect, tabRect))
    {
      NSUInteger tabIndex = [[self tabs] indexOfObject:tab];
      [self exchangeTabWithIndex:tabIndex withTabIndex:0];
    }
    [tab setAsActiveTab];
  }
}

- (BOOL)validateMenuItem:(NSMenuItem*)menuItem
{
  return YES;
}

- (IupCocoaTabCell*)tabCellInPoint:(NSPoint)p
{
  NSUInteger index = 0;
  if (!NSPointInRect(p, [self visibleTabArea]))
    return nil;
  for (index = 0; index < [tabs count]; index++)
  {
    IupCocoaTabCell* tab = [tabs objectAtIndex:index];
    NSRect rect = [tab frame];
    if (NSPointInRect(p, rect))
    {
      return tab;
    }
  }
  return nil;
}

- (NSInteger)destinationCellIndexFromPoint:(NSPoint)p
{
  NSInteger index = 0;
  for (index = 0; index < [tabs count]; index++)
  {
    NSRect rect = [self tabRectFromIndex:index];

    if (self.orientation == IupCocoaTabBarHorizontal)
    {
      CGFloat midX = NSMidX(rect);
      CGFloat minX = NSMinX(rect);
      CGFloat maxX = NSMaxX(rect);
      CGFloat minY = NSMinY(rect);
      CGFloat w = rect.size.width;
      CGFloat h = rect.size.height;

      NSInteger ret;
      NSRect firstRect = NSMakeRect(minX, minY, w/2, h);
      NSRect secondeRect = NSMakeRect(midX, minY, w/2, h);
      if (NSPointInRect(p, firstRect))
      {
        ret = index;
        ret = ret >= 0 ? ret : 0;
        if (destinationIndex != -1 && index == destinationIndex)
        {
          return destinationIndex;
        }
        return ret;
      }
      else if (NSPointInRect(p, secondeRect))
      {
        ret = index + 1;
        if (destinationIndex != -1 && index > destinationIndex)
        {
          ret -= 1;
        }
        else if (destinationIndex != -1 && index == destinationIndex)
        {
          return destinationIndex;
        }
        return ret;
      }

      if (p.x > maxX && index == [tabs count] - 1)
      {
        if (destinationIndex != -1 && index >= destinationIndex)
        {
          return index;
        }
        else
        {
          return index + 1;
        }
      }
    }
    else
    {
      CGFloat midY = NSMidY(rect);
      CGFloat minY = NSMinY(rect);
      CGFloat maxY = NSMaxY(rect);
      CGFloat minX = NSMinX(rect);
      CGFloat w = rect.size.width;
      CGFloat h = rect.size.height;

      NSInteger ret;
      NSRect firstRect = NSMakeRect(minX, minY, w, h/2);
      NSRect secondeRect = NSMakeRect(minX, midY, w, h/2);
      if (NSPointInRect(p, firstRect))
      {
        ret = index;
        ret = ret >= 0 ? ret : 0;
        if (destinationIndex != -1 && index == destinationIndex)
        {
          return destinationIndex;
        }
        return ret;
      }
      else if (NSPointInRect(p, secondeRect))
      {
        ret = index + 1;
        if (destinationIndex != -1 && index > destinationIndex)
        {
          ret -= 1;
        }
        else if (destinationIndex != -1 && index == destinationIndex)
        {
          return destinationIndex;
        }
        return ret;
      }

      if (p.y > maxY && index == [tabs count] - 1)
      {
        if (destinationIndex != -1 && index >= destinationIndex)
        {
          return index;
        }
        else
        {
          return index + 1;
        }
      }
    }
  }
  return -1;
}

- (void)exchangeTabWithIndex:(NSUInteger)one withTabIndex:(NSUInteger)two
{
  NSMutableArray* allTabs = [self tabs];
  [allTabs exchangeObjectAtIndex:one withObjectAtIndex:two];
}
@end


@implementation IupCocoaTabBarView

@synthesize tabs;
@synthesize bgColor;
@synthesize tabBGColor;
@synthesize tabActivedBGColor;
@synthesize tabBorderColor;
@synthesize tabTitleColor;
@synthesize tabActivedTitleColor;
@synthesize smallControlColor;
@synthesize tabFont;
@synthesize delegate;
@synthesize selectedTab;
@synthesize orientation;
@synthesize tabPosition;
@synthesize textOrientation;
@synthesize allowsDragging;
@synthesize allowsTabListMenu;
@synthesize showsCloseButtonOnHover;
@synthesize allowsAddingTabsByDoubleClick;
@synthesize usesMaterialBackground;

- (id)initWithFrame:(NSRect)frame
{
  self = [super initWithFrame:frame];
  if (self)
  {
    tabs = [[NSMutableArray alloc] init];

    bgColor = [[NSColor controlBackgroundColor] retain];
    tabBGColor = [[NSColor underPageBackgroundColor] retain];
    tabActivedBGColor = [[NSColor windowBackgroundColor] retain];
    tabBorderColor = [[NSColor separatorColor] retain];
    tabTitleColor = [[NSColor secondaryLabelColor] retain];
    tabActivedTitleColor = [[NSColor labelColor] retain];
    smallControlColor = [[NSColor secondaryLabelColor] retain];

    tabFont = [[NSFont systemFontOfSize:[NSFont systemFontSize]] retain];

    destinationIndex = -1;
    sourceIndex = -1;
    isDragging = NO;
    isSettling = NO;

    orientation = IupCocoaTabBarHorizontal;
    tabPosition = IupCocoaTabPositionTop;
    textOrientation = IupCocoaTabTextHorizontal;
    allowsDragging = NO;
    allowsTabListMenu = NO;
    showsCloseButtonOnHover = NO;
    allowsAddingTabsByDoubleClick = NO;
    enabled = YES;
    usesMaterialBackground = YES;

    accessibilityElements = [[NSMutableArray alloc] init];
    [self setAccessibilityRole:NSAccessibilityTabGroupRole];
  }
  return self;
}

- (BOOL)isEnabled
{
  return enabled;
}

- (void)setEnabled:(BOOL)isEnabled
{
  enabled = isEnabled;
  [self setAlphaValue:isEnabled ? 1.0 : 0.5];
  [self setNeedsDisplay:YES];
}

- (void)dealloc
{
  [tabs release];
  [bgColor release];
  [tabBGColor release];
  [tabActivedBGColor release];
  [tabBorderColor release];
  [tabTitleColor release];
  [tabActivedTitleColor release];
  [smallControlColor release];
  [tabFont release];

  [tabListControlPath release];
  [trackingArea release];
  [menu release];
  [dragTimer invalidate];
  [draggingTab release];

  [selectedTab release];
  [accessibilityElements release];

  [[NSNotificationCenter defaultCenter] removeObserver:self];

  [super dealloc];
}

-(void)awakeFromNib
{
  if (tabs == nil)
  {
    tabs = [[NSMutableArray alloc] init];
  }
}

- (void)resizeWithOldSuperviewSize:(NSSize)oldSize
{
  [self setNeedsDisplay:YES];
  [self setNeedsLayout:YES];
}

- (void)redraw
{
  [self setNeedsDisplay:YES];
  [self resizeWithOldSuperviewSize:NSZeroSize];
}

- (void)viewDidMoveToWindow
{
  [super viewDidMoveToWindow];

  NSNotificationCenter* nc = [NSNotificationCenter defaultCenter];
  [nc removeObserver:self name:NSWindowDidBecomeKeyNotification object:nil];
  [nc removeObserver:self name:NSWindowDidResignKeyNotification object:nil];
  [nc removeObserver:self name:NSWindowDidBecomeMainNotification object:nil];
  [nc removeObserver:self name:NSWindowDidResignMainNotification object:nil];

  NSWindow* win = [self window];
  if (win)
  {
    [nc addObserver:self selector:@selector(windowActiveStateChanged:) name:NSWindowDidBecomeKeyNotification object:win];
    [nc addObserver:self selector:@selector(windowActiveStateChanged:) name:NSWindowDidResignKeyNotification object:win];
    [nc addObserver:self selector:@selector(windowActiveStateChanged:) name:NSWindowDidBecomeMainNotification object:win];
    [nc addObserver:self selector:@selector(windowActiveStateChanged:) name:NSWindowDidResignMainNotification object:win];
  }
}

- (void)windowActiveStateChanged:(NSNotification*)note
{
  (void)note;
  [self redraw];
}

- (void)syncAccessibilityElements
{
  BOOL rebuild = ([accessibilityElements count] != [tabs count]);
  if (!rebuild)
  {
    NSUInteger i;
    for (i = 0; i < [tabs count]; i++)
    {
      if ([(IupCocoaTabAccessibilityElement*)[accessibilityElements objectAtIndex:i] cell] != [tabs objectAtIndex:i])
      {
        rebuild = YES;
        break;
      }
    }
  }

  if (!rebuild)
    return;

  [accessibilityElements removeAllObjects];
  for (IupCocoaTabCell* tab in tabs)
  {
    IupCocoaTabAccessibilityElement* element = [[[IupCocoaTabAccessibilityElement alloc] init] autorelease];
    [element setCell:tab];
    [element setAccessibilityRole:NSAccessibilityRadioButtonRole];
    [element setAccessibilityParent:self];
    [accessibilityElements addObject:element];
  }
  [self setAccessibilityTabs:accessibilityElements];
  [self setAccessibilityChildren:accessibilityElements];
}

- (void)removeTabCell:(IupCocoaTabCell*)tabCell
{
  NSUInteger index = [[self tabs] indexOfObject:tabCell];
  BOOL was_selected = (tabCell == selectedTab);
  if (index > 0)
  {
    index--;
  }
  [[self tabs] removeObject:tabCell];
  if (was_selected && [tabs count] > 0)
  {
    IupCocoaTabCell* nextTab = [tabs objectAtIndex:index];
    [nextTab setAsActiveTab];
  }
  [self syncAccessibilityElements];
  [self redraw];
}

- (void)mouseUp:(NSEvent*)event
{
  if (isDragging)
  {
    [self finishTabDrag];

    NSUInteger i;
    for (i = 0; i < [tabs count]; i++)
      [[tabs objectAtIndex:i] setIsPressed:NO];
    [self redraw];
    return;
  }

  if (enabled)
  {
    NSPoint p = [event locationInWindow];
    p = [self convertPoint:p fromView:nil];
    IupCocoaTabCell* released_tab = [self tabCellInPoint:p];
    if (released_tab)
      [released_tab setAsActiveTab];
  }

  NSUInteger i;
  for (i = 0; i < [tabs count]; i++)
    [[tabs objectAtIndex:i] setIsPressed:NO];
  [self redraw];

  if (!enabled)
    return;

  if (self.allowsAddingTabsByDoubleClick && event.clickCount == 2)
  {
    NSPoint p =[event locationInWindow];
    p = [self convertPoint:p fromView:nil];
    if ([self isBlankAreaOfTabBarViewInPoint:p])
    {
      IupCocoaTabCell* tab = [self addTabViewWithTitle:@"Untitled"];
      [tab setAsActiveTab];
      [self redraw];
    }
  }
}

- (void)drawRect:(NSRect)dirtyRect
{
  [super drawRect:dirtyRect];

  NSRect rect = [self frame];
  rect.origin = NSZeroPoint;
  if (!usesMaterialBackground)
  {
    [bgColor set];
    NSRectFill(rect);
  }

  [self clampScrollOffset];
  BOOL overflowing = [self isOverflowing];


  if (self.allowsTabListMenu)
  {
    NSRect tabListRect = [self rectForTabListControl];
    tabListRect = NSIntegralRect(tabListRect);

    NSImage* chevron = iupCocoaTintedSymbol(@"chevron.down", tabTitleColor);
    if (chevron)
    {
      NSSize sz = [chevron size];
      CGFloat side = MIN(NSWidth(tabListRect), NSHeight(tabListRect));
      if (sz.width > 0 && sz.height > 0)
      {
        CGFloat scale = side / MAX(sz.width, sz.height);
        sz.width *= scale;
        sz.height *= scale;
      }
      NSRect imageRect = NSMakeRect(NSMidX(tabListRect) - sz.width / 2.0,
                                    NSMidY(tabListRect) - sz.height / 2.0,
                                    sz.width, sz.height);
      [chevron drawInRect:imageRect fromRect:NSZeroRect operation:NSCompositingOperationSourceOver fraction:1.0];
    }
    else
    {
      [tabListControlPath release];
      tabListControlPath = [[NSBezierPath bezierPath] retain];
      int maxY = NSMaxY(tabListRect);
      int minY = NSMinY(tabListRect);
      int minX = NSMinX(tabListRect);
      int maxX = NSMaxX(tabListRect);
      int midX = NSMidX(tabListRect);

      NSPoint p1 = NSMakePoint(midX, minY);
      NSPoint p2 = NSMakePoint(minX, maxY);
      NSPoint p3 = NSMakePoint(maxX, maxY);

      [tabListControlPath moveToPoint:p1];
      [tabListControlPath lineToPoint:p2];
      [tabListControlPath lineToPoint:p3];
      [tabListControlPath lineToPoint:p1];

      [[self tabActivedBGColor] set];
      [tabListControlPath fill];
    }
  }

  if (!usesMaterialBackground)
  {
  NSPoint start;
  NSPoint end;
  [NSBezierPath setDefaultLineWidth:1.0];
  [tabBorderColor set];

  switch(self.tabPosition)
  {
    case IupCocoaTabPositionTop:
      start = NSMakePoint(0, 1);
      end = NSMakePoint(NSMaxX(rect), 1);
      break;
    case IupCocoaTabPositionBottom:
      start = NSMakePoint(0, NSMaxY(rect) - 1);
      end = NSMakePoint(NSMaxX(rect), NSMaxY(rect) - 1);
      break;
    case IupCocoaTabPositionLeft:
      start = NSMakePoint(NSMaxX(rect) - 1, 0);
      end = NSMakePoint(NSMaxX(rect) - 1, NSMaxY(rect));
      break;
    case IupCocoaTabPositionRight:
      start = NSMakePoint(1, 0);
      end = NSMakePoint(1, NSMaxY(rect));
      break;
  }
  [NSBezierPath strokeLineFromPoint:start toPoint:end];
  }

  NSInteger index = 0;
  for (index = 0; index < [tabs count]; ++index)
  {
    IupCocoaTabCell* tab = [tabs objectAtIndex:index];
    NSRect rect = [self tabRectFromIndex:index];
    if (tab == draggingTab)
      rect.origin = dragOrigin;
    else if ([tab hasDisplayOrigin])
      rect.origin = [tab displayOrigin];
    [tab setFrame:rect];
  }

  [NSGraphicsContext saveGraphicsState];
  if (overflowing)
  {
    CGFloat tabListWidth = self.allowsTabListMenu ? kWidthOfTabList : 0;
    NSRectClip(NSMakeRect(tabListWidth, 0, NSWidth(rect) - tabListWidth - kScrollArrowsWidth, NSHeight(rect)));
  }

  /* the group sits on a rounded track, with a separator between plain neighbours */
  if (usesMaterialBackground && self.orientation == IupCocoaTabBarHorizontal && [tabs count] > 0)
  {
    NSRect first = [self tabRectFromIndex:0];
    NSRect last = [self tabRectFromIndex:[tabs count] - 1];
    NSRect track = NSMakeRect(NSMinX(first), NSMinY(first) + 3.0,
                              NSMaxX(last) - NSMinX(first), NSHeight(first) - 6.0);
    NSUInteger i;

    [iupCocoaTabTrackColor() set];
    [[NSBezierPath bezierPathWithRoundedRect:track xRadius:7.0 yRadius:7.0] fill];

    [[NSColor separatorColor] set];

    for (i = 1; i < [tabs count]; i++)
    {
      IupCocoaTabCell* before = [tabs objectAtIndex:i - 1];
      IupCocoaTabCell* tab = [tabs objectAtIndex:i];
      NSRect tabRect;

      if ([before isActived] || [tab isActived] || before == draggingTab || tab == draggingTab)
        continue;

      tabRect = [tab frame];
      NSRectFillUsingOperation(NSMakeRect(floor(NSMinX(tabRect)), NSMidY(tabRect) - 6.5, 1.0, 13.0),
                               NSCompositingOperationSourceOver);
    }
  }

  [self removeAllToolTips];
  for (index = 0; index < [tabs count]; ++index)
  {
    IupCocoaTabCell* tab = [tabs objectAtIndex:index];
    NSRect tipRect = NSIntersectionRect([tab frame], [self visibleTabArea]);
    if (!NSIsEmptyRect(tipRect))
      [self addToolTipRect:tipRect owner:[tab title] userData:nil];
    if (tab != draggingTab)
      [tab draw];
  }

  if (draggingTab)
  {
    NSShadow* shadow = [[[NSShadow alloc] init] autorelease];
    [NSGraphicsContext saveGraphicsState];
    [shadow setShadowOffset:NSMakeSize(0, -1)];
    [shadow setShadowBlurRadius:4.0];
    [shadow setShadowColor:[NSColor colorWithCalibratedWhite:0.0 alpha:0.3]];
    [shadow set];
    [draggingTab draw];
    [NSGraphicsContext restoreGraphicsState];
  }

  [NSGraphicsContext restoreGraphicsState];

  if (overflowing)
    [self drawScrollArrows];

  [self syncAccessibilityElements];
}

- (void)drawScrollArrow:(NSString*)symbol inRect:(NSRect)arrowRect pointsLeft:(BOOL)left enabled:(BOOL)isEnabled
{
  NSColor* color = isEnabled ? tabTitleColor : [tabTitleColor colorWithAlphaComponent:0.3];
  NSImage* image = iupCocoaTintedSymbol(symbol, color);

  if (image)
  {
    NSSize sz = [image size];
    CGFloat side = MIN(NSWidth(arrowRect), NSHeight(arrowRect)) * 0.5;
    if (sz.width > 0 && sz.height > 0)
    {
      CGFloat scale = side / MAX(sz.width, sz.height);
      sz.width *= scale;
      sz.height *= scale;
    }
    [image drawInRect:NSMakeRect(NSMidX(arrowRect) - sz.width / 2.0, NSMidY(arrowRect) - sz.height / 2.0, sz.width, sz.height)
             fromRect:NSZeroRect operation:NSCompositingOperationSourceOver fraction:1.0];
  }
  else
  {
    NSBezierPath* path = [NSBezierPath bezierPath];
    CGFloat midX = NSMidX(arrowRect), midY = NSMidY(arrowRect);
    CGFloat dx = left ? 3.0 : -3.0;
    [path moveToPoint:NSMakePoint(midX + dx, midY - 5.0)];
    [path lineToPoint:NSMakePoint(midX - dx, midY)];
    [path lineToPoint:NSMakePoint(midX + dx, midY + 5.0)];
    [path closePath];
    [color set];
    [path fill];
  }
}

- (void)drawScrollArrows
{
  NSRect arrows = [self rectForScrollArrows];
  NSRect leftRect = NSMakeRect(NSMinX(arrows), NSMinY(arrows), NSWidth(arrows) / 2.0, NSHeight(arrows));
  NSRect rightRect = NSMakeRect(NSMidX(arrows), NSMinY(arrows), NSWidth(arrows) / 2.0, NSHeight(arrows));
  CGFloat minimum = [self visibleTabWidth] - [self totalLayoutWidthOfTabs];

  [self drawScrollArrow:@"chevron.left" inRect:leftRect pointsLeft:YES enabled:(scrollOffset < 0)];
  [self drawScrollArrow:@"chevron.right" inRect:rightRect pointsLeft:NO enabled:(scrollOffset > minimum)];
}

- (void)scrollWheel:(NSEvent*)event
{
  CGFloat delta;

  if (![self isOverflowing])
  {
    [super scrollWheel:event];
    return;
  }

  delta = [event deltaX];
  if (delta == 0)
    delta = [event deltaY];

  [self scrollTabsBy:delta * 10.0];
}

- (id)addTabViewWithTitle:(NSString*)title
{
  return [self addTabViewWithTitle:title image:nil];
}

- (id)addTabViewWithTitle:(NSString*)title image:(NSImage*)image
{
  IupCocoaTabCell* tab = [IupCocoaTabCell tabCellWithTabBarView:self title:title image:image];

  if ([[self delegate] respondsToSelector:@selector(tabWillBeCreated:)])
  {
    [[self delegate] tabWillBeCreated:tab];
  }

  [tabs addObject:tab];

  NSUInteger tabIndex = [[self tabs] indexOfObject:tab];
  NSRect tabBarViewRect = [self bounds];
  NSRect tabRect = [self tabRectFromIndex:tabIndex];
  if (!CGRectContainsRect(tabBarViewRect, tabRect))
  {
    [self exchangeTabWithIndex:tabIndex withTabIndex:0];
  }

  [tab setAsActiveTab];

  if ([[self delegate] respondsToSelector:@selector(tabDidBeCreated:)])
  {
    [[self delegate] tabDidBeCreated:tab];
  }

  [self redraw];
  return tab;
}

- (void)mouseDown:(NSEvent*)theEvent
{
  if (!enabled)
    return;

  NSPoint p = [theEvent locationInWindow];
  p = [self convertPoint:p fromView:nil];
  pressPoint = p;

  if ([self isOverflowing] && NSPointInRect(p, [self rectForScrollArrows]))
  {
    NSRect arrows = [self rectForScrollArrows];
    CGFloat step = [self visibleTabWidth] / 2.0;
    [self scrollTabsBy:(p.x < NSMidX(arrows)) ? step : -step];
    return;
  }

  if (self.allowsTabListMenu)
  {
    NSRect rectOfTabList;
    if (self.orientation == IupCocoaTabBarHorizontal)
    {
      rectOfTabList = NSMakeRect(0, 0, kWidthOfTabList, kHeightOfTabList);
    }
    else
    {
      rectOfTabList = NSMakeRect(0, 0, [self frame].size.width, kHeightOfTabList);
    }

    if (NSPointInRect(p, rectOfTabList))
    {
      [NSMenu popUpContextMenu:[self tabsMenu] withEvent:theEvent forView:self];
    }
  }


  NSUInteger index = 0;
  BOOL in_area = NSPointInRect(p, [self visibleTabArea]);
  for (index = 0; index < [tabs count]; ++ index)
  {
    IupCocoaTabCell* tab = [tabs objectAtIndex:index];
    BOOL inside = in_area && NSPointInRect(p, [tab frame]);
    [tab setIsPressed:inside];

    if (in_area)
      [tab mouseDown:theEvent];
  };

  [self redraw];

  isDragging = NO;
}

- (void)mouseMoved:(NSEvent*)theEvent
{
  if (!enabled)
    return;

  NSUInteger index = 0;
  for (index = 0; index < [tabs count]; ++ index)
  {
    IupCocoaTabCell* tab = [tabs objectAtIndex:index];
    [tab mouseMoved:theEvent];
  };

  [self redraw];
}

- (void)mouseEntered:(NSEvent*)theEvent
{
  [self mouseMoved:theEvent];
}

- (void)mouseExited:(NSEvent*)theEvent
{
  NSUInteger index = 0;
  for (index = 0; index < [tabs count]; ++index)
  {
    [[tabs objectAtIndex:index] setIsHovered:NO];
    [[tabs objectAtIndex:index] setCanDrawCloseButton:NO];
  }

  [self redraw];
}

- (void)setFrame:(NSRect)frame
{
  [super setFrame:frame];
  [self scrollTabIntoView:selectedTab];
  [self removeTrackingArea:trackingArea];
  [trackingArea release];

  NSTrackingAreaOptions options = (NSTrackingActiveAlways | NSTrackingInVisibleRect | NSTrackingMouseEnteredAndExited | NSTrackingMouseMoved);
  trackingArea = [[NSTrackingArea alloc] initWithRect:[self frame] options:options owner:self userInfo:nil];
  [self addTrackingArea:trackingArea];
}

- (void)setBounds:(NSRect)bounds
{
  [super setBounds:bounds];
  [self removeTrackingArea:trackingArea];
  [trackingArea release];

  NSTrackingAreaOptions options = (NSTrackingActiveAlways | NSTrackingInVisibleRect | NSTrackingMouseEnteredAndExited | NSTrackingMouseMoved);
  trackingArea = [[NSTrackingArea alloc] initWithRect:[self bounds] options:options owner:self userInfo:nil];
  [self addTrackingArea:trackingArea];
}

- (NSDragOperation)draggingSourceOperationMaskForLocal:(BOOL)flag
{
  return NSDragOperationNone;
}

- (void)finishTabDrag
{
  IupCocoaTabCell* dragged_tab = draggingTab;
  NSInteger final_index = dragged_tab? [tabs indexOfObject:dragged_tab]: NSNotFound;

  if (dragged_tab && final_index != NSNotFound && final_index != sourceIndex)
  {
    BOOL allow = YES;
    if (delegate && [delegate respondsToSelector:@selector(tabWillReorderFromIndex:toIndex:)])
      allow = [delegate tabWillReorderFromIndex:sourceIndex toIndex:final_index];

    if (!allow)
    {
      [dragged_tab retain];
      [tabs removeObjectAtIndex:final_index];
      [tabs insertObject:dragged_tab atIndex:sourceIndex];
      [dragged_tab release];
    }
  }

  isDragging = NO;
  isSettling = YES;
  sourceIndex = -1;
  destinationIndex = -1;
  [self startDragAnimation];
}

static CGFloat cocoaTabBarEase(CGFloat from, CGFloat to, BOOL* done)
{
  CGFloat delta = to - from;
  if (fabs(delta) < 0.5)
    return to;
  *done = NO;
  return from + delta * 0.35;
}

- (void)startDragAnimation
{
  if (dragTimer)
    return;
  dragTimer = [NSTimer timerWithTimeInterval:1.0 / 60.0 target:self selector:@selector(dragAnimationTick:) userInfo:nil repeats:YES];
  [[NSRunLoop currentRunLoop] addTimer:dragTimer forMode:NSRunLoopCommonModes];
}

- (void)stopDragAnimation
{
  NSUInteger i;
  [dragTimer invalidate];
  dragTimer = nil;
  for (i = 0; i < [tabs count]; i++)
    [[tabs objectAtIndex:i] setHasDisplayOrigin:NO];
  [draggingTab setIsDraggingTab:NO];
  [draggingTab release];
  draggingTab = nil;
  isSettling = NO;
  [self redraw];
}

- (void)dragAnimationTick:(NSTimer*)timer
{
  BOOL done = YES;
  NSUInteger i;
  (void)timer;

  for (i = 0; i < [tabs count]; i++)
  {
    IupCocoaTabCell* tab = [tabs objectAtIndex:i];
    NSPoint target = [self tabRectFromIndex:i].origin;
    NSPoint origin;

    if (tab == draggingTab)
    {
      if (!isSettling)
        continue;
      dragOrigin.x = cocoaTabBarEase(dragOrigin.x, target.x, &done);
      dragOrigin.y = cocoaTabBarEase(dragOrigin.y, target.y, &done);
      continue;
    }

    origin = [tab hasDisplayOrigin] ? [tab displayOrigin] : target;
    origin.x = cocoaTabBarEase(origin.x, target.x, &done);
    origin.y = cocoaTabBarEase(origin.y, target.y, &done);
    [tab setDisplayOrigin:origin];
    [tab setHasDisplayOrigin:YES];
  }

  if (done && isSettling)
    [self stopDragAnimation];
  else
    [self setNeedsDisplay:YES];
}

- (void)mouseDragged:(NSEvent*)theEvent
{
  if (!self.allowsDragging)
  {
    [super mouseDragged:theEvent];
    return;
  }

  NSPoint p = [theEvent locationInWindow];
  p = [self convertPoint:p fromView:nil];

  if (!isDragging && fabs(p.x - pressPoint.x) < kTabDragThreshold && fabs(p.y - pressPoint.y) < kTabDragThreshold)
    return;

  {
    NSUInteger i;
    for (i = 0; i < [tabs count]; i++)
      [[tabs objectAtIndex:i] setIsPressed:NO];
  }

  if (!isDragging)
  {
    if (isSettling)
      [self stopDragAnimation];
    [draggingTab release];
    draggingTab = [[self tabCellInPoint:pressPoint] retain];
    isDragging = YES;
    if (draggingTab != nil)
    {
      NSUInteger i;
      sourceIndex = [tabs indexOfObject:draggingTab];
      dragOrigin = [self tabRectFromIndex:sourceIndex].origin;
      dragGrabOffset = (self.orientation == IupCocoaTabBarHorizontal) ? pressPoint.x - dragOrigin.x : pressPoint.y - dragOrigin.y;
      [draggingTab setIsDraggingTab:YES];
      for (i = 0; i < [tabs count]; i++)
      {
        IupCocoaTabCell* tab = [tabs objectAtIndex:i];
        [tab setDisplayOrigin:[self tabRectFromIndex:i].origin];
        [tab setHasDisplayOrigin:YES];
      }
      [self startDragAnimation];
    }
  }

  if (draggingTab == nil)
    return;

  {
    NSInteger current_index = [tabs indexOfObject:draggingTab];
    NSInteger new_index = [self destinationCellIndexFromPoint:p];
    NSRect first = [self tabRectFromIndex:0];
    NSRect last = [self tabRectFromIndex:[tabs count] - 1];
    NSRect mine = [self tabRectFromIndex:current_index];

    if (self.orientation == IupCocoaTabBarHorizontal)
    {
      dragOrigin.x = p.x - dragGrabOffset;
      if (dragOrigin.x < NSMinX(first)) dragOrigin.x = NSMinX(first);
      if (dragOrigin.x > NSMaxX(last) - NSWidth(mine)) dragOrigin.x = NSMaxX(last) - NSWidth(mine);
    }
    else
    {
      dragOrigin.y = p.y - dragGrabOffset;
      if (dragOrigin.y < NSMinY(last)) dragOrigin.y = NSMinY(last);
      if (dragOrigin.y > NSMaxY(first) - NSHeight(mine)) dragOrigin.y = NSMaxY(first) - NSHeight(mine);
    }

    if (current_index != NSNotFound && new_index != -1 && new_index != current_index)
    {
      if (new_index > (NSInteger)[tabs count] - 1)
        new_index = (NSInteger)[tabs count] - 1;

      [draggingTab retain];
      [tabs removeObjectAtIndex:current_index];
      [tabs insertObject:draggingTab atIndex:new_index];
      [draggingTab release];

      destinationIndex = new_index;
    }
    [self setNeedsDisplay:YES];
  }
}

#pragma mark - NSDraggingSource

- (NSDragOperation)draggingSession:(NSDraggingSession*)session sourceOperationMaskForDraggingContext:(NSDraggingContext)context
{
  return NSDragOperationMove;
}

- (void)setTabFont:(NSFont*)newFont
{
  if (tabFont != newFont)
  {
    [tabFont release];
    tabFont = [newFont retain];
  }
}

- (void)setTabs:(NSMutableArray*)newTabs
{
  if (tabs != newTabs)
  {
    [tabs release];
    tabs = [newTabs retain];
  }
}

- (void)setSelectedTab:(IupCocoaTabCell*)newSelectedTab
{
  if (selectedTab != newSelectedTab)
  {
    [selectedTab release];
    selectedTab = [newSelectedTab retain];
  }
  [self scrollTabIntoView:selectedTab];
}

- (void)setBgColor:(NSColor*)newBgColor
{
  if (bgColor != newBgColor)
  {
    [bgColor release];
    bgColor = [newBgColor retain];
  }
}

- (void)setTabBGColor:(NSColor*)newTabBGColor
{
  if (tabBGColor != newTabBGColor)
  {
    [tabBGColor release];
    tabBGColor = [newTabBGColor retain];
  }
}

- (void)setTabActivedBGColor:(NSColor*)newTabActivedBGColor
{
  if (tabActivedBGColor != newTabActivedBGColor)
  {
    [tabActivedBGColor release];
    tabActivedBGColor = [newTabActivedBGColor retain];
  }
}

- (void)setTabBorderColor:(NSColor*)newTabBorderColor
{
  if (tabBorderColor != newTabBorderColor)
  {
    [tabBorderColor release];
    tabBorderColor = [newTabBorderColor retain];
  }
}

- (void)setTabTitleColor:(NSColor*)newTabTitleColor
{
  if (tabTitleColor != newTabTitleColor)
  {
    [tabTitleColor release];
    tabTitleColor = [newTabTitleColor retain];
  }
}

- (void)setTabActivedTitleColor:(NSColor*)newTabActivedTitleColor
{
  if (tabActivedTitleColor != newTabActivedTitleColor)
  {
    [tabActivedTitleColor release];
    tabActivedTitleColor = [newTabActivedTitleColor retain];
  }
}

- (void)setSmallControlColor:(NSColor*)newSmallControlColor
{
  if (smallControlColor != newSmallControlColor)
  {
    [smallControlColor release];
    smallControlColor = [newSmallControlColor retain];
  }
}

@end


#ifdef GNUSTEP
static NSAttributedString* cocoaTabTruncatedTitle(NSAttributedString* title, CGFloat width)
{
  if (width <= 0 || [title length] == 0 || [title size].width <= width)
    return title;

  NSString* text = [title string];
  NSDictionary* attrs = [title attributesAtIndex:0 effectiveRange:NULL];
  NSUInteger lo = 0, hi = [text length];
  while (lo < hi)
  {
    NSUInteger mid = (lo + hi + 1) / 2;
    NSString* candidate = [[text substringToIndex:mid] stringByAppendingString:@"\u2026"];
    if ([candidate sizeWithAttributes:attrs].width <= width)
      lo = mid;
    else
      hi = mid - 1;
  }
  return [[[NSAttributedString alloc] initWithString:[[text substringToIndex:lo] stringByAppendingString:@"\u2026"] attributes:attrs] autorelease];
}
#endif

@implementation IupCocoaTabCell

@synthesize path;
@synthesize frame;
@synthesize isActived;
@synthesize tabBarView;
@synthesize title;
@synthesize titleAttributedString;
@synthesize canDrawCloseButton;
@synthesize isDraggingTab;
@synthesize displayOrigin;
@synthesize hasDisplayOrigin;
@synthesize image;
@synthesize hasCloseButton;
@synthesize titleColor;

- (void)dealloc
{
  [path release];
  [title release];
  [titleColor release];
  [titleAttributedString release];
  [image release];
  [super dealloc];
}

+ (id)tabCellWithTabBarView:(IupCocoaTabBarView*)tabBarView title:(NSString*)aTittle image:(NSImage*)anImage
{
  IupCocoaTabCell* tabCell = [[[IupCocoaTabCell alloc] init] autorelease];
  [tabCell setTabBarView:tabBarView];
  [tabCell setIsActived:NO];
  [tabCell setTitle:aTittle];
  [tabCell setImage:anImage];
  [tabCell setCanDrawCloseButton:NO];
  [tabCell setHasCloseButton:NO];
  [tabCell setIsDraggingTab:NO];
  return tabCell;
}

- (NSRect)closeButtonRect
{
  NSRect tabRect = [self frame];
  NSRect rect;

  CGFloat buttonAreaSize = kTabCloseButtonArea;
  CGFloat midY = NSMidY(tabRect);
#ifdef GNUSTEP
  CGFloat x = NSMaxX(tabRect) - buttonAreaSize;
#else
  CGFloat x = NSMinX(tabRect) + 2.0;
#endif

  rect = NSMakeRect(x, midY - buttonAreaSize / 2.0, buttonAreaSize, buttonAreaSize);

  rect = CGRectInset(rect, (buttonAreaSize - kCloseButtonWidth) / 2.0, (buttonAreaSize - kCloseButtonWidth) / 2.0);
  return rect;
}

- (void)drawCloseButtonWithColor:(NSColor*)color
{
  NSRect closeButtonRect = [self closeButtonRect];
  NSBezierPath* closeButtonPath = [NSBezierPath bezierPath];
  CGFloat minX = NSMinX(closeButtonRect);
  CGFloat maxX = NSMaxX(closeButtonRect);
  CGFloat minY = NSMinY(closeButtonRect);
  CGFloat maxY = NSMaxY(closeButtonRect);

  NSPoint leftBottomPoint = NSMakePoint(minX, minY);
  NSPoint leftTopPoint = NSMakePoint(minX, maxY);
  NSPoint rightBottomPoint = NSMakePoint(maxX, minY);
  NSPoint rightTopPoint = NSMakePoint(maxX, maxY);

  [closeButtonPath moveToPoint:leftBottomPoint];
  [closeButtonPath lineToPoint:rightTopPoint];

  [closeButtonPath moveToPoint:leftTopPoint];
  [closeButtonPath lineToPoint:rightBottomPoint];

  [closeButtonPath setLineWidth:2.0];
  [color set];

  [closeButtonPath stroke];
}

- (void)draw
{
  NSRect rect = [self frame];
  [path release];
  path = [[NSBezierPath bezierPathWithRect:rect] retain];
  [path setLineWidth:1.0];

  NSWindow* hostWindow = [[self tabBarView] window];
  BOOL windowActive = (!hostWindow || [hostWindow isKeyWindow] || [hostWindow isMainWindow]);
  BOOL accentActive = [self isActived] && windowActive && iupCocoaTabsLiquidGlass() && [[self tabBarView] usesMaterialBackground];

  if ([[self tabBarView] usesMaterialBackground])
  {
    NSRect capsule = NSInsetRect(rect, 2.0, 3.0);
    NSBezierPath* pill = [NSBezierPath bezierPathWithRoundedRect:capsule xRadius:6.0 yRadius:6.0];

    if ([self isActived])
    {
      if (accentActive)
      {
        [[NSColor controlAccentColor] set];
        [pill fill];
      }
      else
      {
        NSColor* fillColor = iupGlobalIsDarkMode() ? [[NSColor whiteColor] colorWithAlphaComponent:0.20] : [NSColor controlBackgroundColor];

        NSGraphicsContext* gc = [NSGraphicsContext currentContext];
        [gc saveGraphicsState];
        NSShadow* shadow = [[[NSShadow alloc] init] autorelease];
        [shadow setShadowColor:[[NSColor blackColor] colorWithAlphaComponent:0.18]];
        [shadow setShadowOffset:NSMakeSize(0.0, -1.0)];
        [shadow setShadowBlurRadius:2.5];
        [shadow set];
        [fillColor set];
        [pill fill];
        [gc restoreGraphicsState];
      }
    }
    else if (isHovered)
    {
      [iupCocoaTabTrackColor() set];
      [pill fill];
    }

    if (isPressed && ![self isActived])
    {
      [[[NSColor labelColor] colorWithAlphaComponent:0.12] set];
      [pill fill];
    }
  }
  else
  {
    if ([self isActived])
      [[[self tabBarView] tabActivedBGColor] set];
    else
      [[[self tabBarView] tabBGColor] set];
    [path fill];

    if (isHovered && ![self isActived])
    {
      [iupCocoaTabTrackColor() set];
      [path fill];
    }

    [[[self tabBarView] tabBorderColor] set];
    NSUInteger myIndex = [[[self tabBarView] tabs] indexOfObject:self];
    NSUInteger tabCount = [[[self tabBarView] tabs] count];

    if ([[self tabBarView] orientation] == IupCocoaTabBarHorizontal)
    {
      if (myIndex < tabCount - 1)
        [NSBezierPath strokeLineFromPoint:NSMakePoint(NSMaxX(rect), NSMinY(rect))
                                  toPoint:NSMakePoint(NSMaxX(rect), NSMaxY(rect))];
    }
    else
    {
      if (myIndex < tabCount - 1)
        [NSBezierPath strokeLineFromPoint:NSMakePoint(NSMinX(rect), NSMinY(rect))
                                  toPoint:NSMakePoint(NSMaxX(rect), NSMinY(rect))];
    }

    if ([self isActived])
    {
      NSBezierPath* accent = [NSBezierPath bezierPath];
      [accent setLineWidth:2.0];
      [[NSColor controlAccentColor] set];
      switch ([[self tabBarView] tabPosition])
      {
        case IupCocoaTabPositionTop:
          [accent moveToPoint:NSMakePoint(NSMinX(rect), NSMinY(rect) + 1)];
          [accent lineToPoint:NSMakePoint(NSMaxX(rect), NSMinY(rect) + 1)];
          break;
        case IupCocoaTabPositionBottom:
          [accent moveToPoint:NSMakePoint(NSMinX(rect), NSMaxY(rect) - 1)];
          [accent lineToPoint:NSMakePoint(NSMaxX(rect), NSMaxY(rect) - 1)];
          break;
        case IupCocoaTabPositionLeft:
          [accent moveToPoint:NSMakePoint(NSMaxX(rect) - 1, NSMinY(rect))];
          [accent lineToPoint:NSMakePoint(NSMaxX(rect) - 1, NSMaxY(rect))];
          break;
        case IupCocoaTabPositionRight:
          [accent moveToPoint:NSMakePoint(NSMinX(rect) + 1, NSMinY(rect))];
          [accent lineToPoint:NSMakePoint(NSMinX(rect) + 1, NSMaxY(rect))];
          break;
      }
      [accent stroke];
    }

    if (isPressed && ![self isActived])
    {
      [[[NSColor labelColor] colorWithAlphaComponent:0.12] set];
      [path fill];
    }
  }


  NSMutableDictionary* attrs = [NSMutableDictionary dictionary];
  NSColor* fontColor;
  if (accentActive)
    fontColor = [NSColor alternateSelectedControlTextColor];
  else if ([self titleColor])
    fontColor = [self titleColor];
  else if ([self isActived] || [[self tabBarView] usesMaterialBackground])
    fontColor = [[self tabBarView] tabActivedTitleColor];
  else
    fontColor = [[self tabBarView] tabTitleColor];
  NSMutableParagraphStyle* p = [[[NSMutableParagraphStyle alloc] init] autorelease];

  p.alignment = NSTextAlignmentCenter;
  p.lineBreakMode = NSLineBreakByTruncatingTail;

  [attrs setObject:[[self tabBarView] tabFont] forKey:NSFontAttributeName];
  [attrs setObject:fontColor forKey:NSForegroundColorAttributeName];
  [attrs setObject:p forKey:NSParagraphStyleAttributeName];

  NSString* currentTitle = [self title];
  if (currentTitle == nil)
  {
    currentTitle = @"";
  }

  NSMutableAttributedString* mas = [[[NSMutableAttributedString alloc] initWithString:currentTitle attributes:attrs] autorelease];

  [self setTitleAttributedString:mas];

  CGFloat leftOffset = 0.0;
#ifndef GNUSTEP
  CGFloat closeOffset = [self hasCloseButton] ? kTabCloseButtonArea : 0.0;
#else
  CGFloat closeOffset = 0.0;
#endif
  if (self.image)
  {
    CGFloat imageSize = 16.0;
    CGFloat imagePadding = 4.0;
    NSRect tabFrame = [self frame];

    NSRect imageRect;
    imageRect.size = NSMakeSize(imageSize, imageSize);

    imageRect.origin.x = tabFrame.origin.x + closeOffset + 4.0;
    imageRect.origin.y = tabFrame.origin.y + (tabFrame.size.height - imageSize) / 2.0;
    leftOffset = closeOffset + 4.0 + imageSize + imagePadding;

    [self.image drawInRect:imageRect
                  fromRect:NSZeroRect
                 operation:NSCompositingOperationSourceOver
                  fraction:1.0];
  }

  NSRect titleRect = [self frame];
  CGFloat fontHeight = self.titleAttributedString.size.height;

  BOOL isVerticalText = ([[self tabBarView] textOrientation] == IupCocoaTabTextVertical) &&
                        ([[self tabBarView] orientation] == IupCocoaTabBarVertical);

  if (isVerticalText)
  {
    NSGraphicsContext* context = [NSGraphicsContext currentContext];
    [context saveGraphicsState];

    NSRect tabFrame = [self frame];
    CGFloat centerX = NSMidX(tabFrame);
    CGFloat centerY = NSMidY(tabFrame);

    NSAffineTransform* transform = [NSAffineTransform transform];
    [transform translateXBy:centerX yBy:centerY];
    [transform rotateByDegrees:90];
    [transform translateXBy:-centerX yBy:-centerY];
    [transform concat];

    CGFloat drawWidth = tabFrame.size.height;
    CGFloat drawHeight = tabFrame.size.width;

    NSRect drawRect;
    drawRect.origin.x = centerX - drawWidth / 2.0;
    drawRect.origin.y = centerY - drawHeight / 2.0;
    drawRect.size.width = drawWidth;
    drawRect.size.height = drawHeight;

    CGFloat screenVerticalMargin = 6.0;
    drawRect.origin.x += screenVerticalMargin;
    drawRect.size.width -= 2 * screenVerticalMargin;

    CGFloat screenHorizontalMargin = 2.0;
    drawRect.origin.y += screenHorizontalMargin;
    drawRect.size.height -= 2 * screenHorizontalMargin;

    CGFloat textHeight = self.titleAttributedString.size.height;
    CGFloat yOffset = (drawRect.size.height - textHeight) / 2.0;
    if (yOffset > 0)
    {
      drawRect.origin.y += yOffset;
      drawRect.size.height = textHeight;
    }

#ifdef GNUSTEP
    [cocoaTabTruncatedTitle(self.titleAttributedString, drawRect.size.width) drawInRect:drawRect];
#else
    [self.titleAttributedString drawInRect:drawRect];
#endif

    [context restoreGraphicsState];
  }
  else
  {
    int yOffset = (titleRect.size.height - fontHeight) / 2.0;
    titleRect.size.height = fontHeight;
    titleRect.origin.y += yOffset;

    CGFloat leftInset = (leftOffset > 0.0) ? leftOffset : closeOffset + 6.0;
    CGFloat rightInset;

    if ([self hasCloseButton] && closeOffset == 0.0)
    {
      rightInset = kTabCloseButtonArea;
    }
    else
    {
      rightInset = 6.0;
    }

    titleRect.origin.x += leftInset;
    titleRect.size.width -= (leftInset + rightInset);

#ifdef GNUSTEP
    [cocoaTabTruncatedTitle(self.titleAttributedString, titleRect.size.width) drawInRect:titleRect];
#else
    [self.titleAttributedString drawInRect:titleRect];
#endif
  }

  if ([self hasCloseButton])
  {
    NSColor* closeColor = accentActive ? fontColor : [[self tabBarView] smallControlColor];
    if (![[self tabBarView] showsCloseButtonOnHover])
    {
      [self drawCloseButtonWithColor:closeColor];
    }
    else
    {
      if ([self canDrawCloseButton])
      {
        [self drawCloseButtonWithColor:closeColor];
      }
    }
  }
}

- (void)setAsActiveTab
{
  if ([[self tabBarView] selectedTab] == self)
  {
    return ;
  }

  NSUInteger index = 0;
  NSMutableArray* tabs = [[self tabBarView] tabs];
  for (index = 0; index < [tabs count]; ++ index)
  {
    IupCocoaTabCell* tab = [tabs objectAtIndex:index];
    [tab setIsActived:NO];
  }

  if ([[[self tabBarView] delegate] respondsToSelector:@selector(tabWillActive:)])
  {
    [[[self tabBarView] delegate] tabWillActive:self];
  }

  [self setIsActived:YES];

  if ([[[self tabBarView] delegate] respondsToSelector:@selector(tabDidActived:)])
  {
    [[[self tabBarView] delegate] tabDidActived:self];
  }
  [[self tabBarView] setSelectedTab:self];
  [[self tabBarView] setNeedsDisplay:YES];
}

- (void)mouseDown:(NSEvent*)theEvent
{
  if (![self hasCloseButton])
  {
    return;
  }

  NSPoint p = [theEvent locationInWindow];
  p = [[self tabBarView] convertPoint:p fromView:[[[self tabBarView] window] contentView]];

  if (NSPointInRect(p ,[self closeButtonRect]))
  {
    id delegate = [[self tabBarView] delegate];
    BOOL shouldClose = YES;
    if ([delegate respondsToSelector:@selector(tabWillClose:)])
    {
      shouldClose = [delegate tabWillClose:self];
    }

    if (shouldClose)
    {
      [[self tabBarView] removeTabCell:self];
      if ([delegate respondsToSelector:@selector(tabDidClosed:)])
      {
        [delegate tabDidClosed:self];
      }
    }
  }

}

- (void)mouseMoved:(NSEvent*)theEvent
{
  NSPoint p = [theEvent locationInWindow];
  p = [[self tabBarView] convertPoint:p fromView:[[[self tabBarView] window] contentView]];

  isHovered = NSPointInRect(p, [self frame]);

  if (![self hasCloseButton] || ![[self tabBarView] showsCloseButtonOnHover])
  {
    canDrawCloseButton = NO;
    return;
  }

  canDrawCloseButton = isHovered;
}

- (void)setIsHovered:(BOOL)flag
{
  isHovered = flag;
}

- (void)setIsPressed:(BOOL)flag
{
  isPressed = flag;
}

- (void)setTitle:(NSString*)newTitle
{
  if (title != newTitle)
  {
    [title release];
    title = [newTitle copy];
  }
}

- (void)setImage:(NSImage*)newImage
{
  if (image != newImage)
  {
    [image release];
    image = [newImage retain];
  }
}

- (void)setTitleAttributedString:(NSMutableAttributedString*)newTitleAttributedString
{
  if (titleAttributedString != newTitleAttributedString)
  {
    [titleAttributedString release];
    titleAttributedString = [newTitleAttributedString retain];
  }
}

@end


