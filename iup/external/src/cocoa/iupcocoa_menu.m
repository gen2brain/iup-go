/** \file
 * \brief Menu Resources for Cocoa
 *
 * See Copyright Notice in "iup.h"
 */

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>

#include "iup.h"
#include "iupkey.h"
#include "iupcbs.h"

#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_label.h"
#include "iup_drv.h"
#include "iup_drvfont.h"
#include "iup_image.h"
#include "iup_menu.h"

#include "iupcocoa_drv.h"


static Ihandle* s_currentIupApplicationMenu = NULL;
static NSMenu* s_defaultApplicationMenu = NULL;

static const void* MENUITEM_TARGET_ASSOCIATED_OBJ_KEY = &MENUITEM_TARGET_ASSOCIATED_OBJ_KEY;
static const void* MENU_DELEGATE_ASSOCIATED_OBJ_KEY = &MENU_DELEGATE_ASSOCIATED_OBJ_KEY;
/* Used when an IupMenuItem is placed directly on the menu bar, which requires wrapping it in a submenu on macOS. */
static const void* MENUBAR_ITEM_WRAPPER_KEY = &MENUBAR_ITEM_WRAPPER_KEY;
#ifndef GNUSTEP
static const void* APPMENU_PROXY_KEY = &APPMENU_PROXY_KEY;
#define COCOA_APPMENU_PREFS_TAG 0x49505246
#endif

static void cocoaMenuUpdateImage(Ihandle* ih);
static void cocoaMenuItemUpdateRadioGroup(Ihandle* ih);
static char* cocoaMenuItemGetActiveAttrib(Ihandle* ih);

/*******************************************************************************************/
/* Helper Objects                                                                          */
/*******************************************************************************************/

@interface IupCocoaMenuDelegate : NSObject<NSMenuDelegate>
{
  Ihandle* _ih;
}
@property (nonatomic, assign) Ihandle* ih;
- (instancetype) initWithIhandle:(Ihandle*)ih;
@end

@implementation IupCocoaMenuDelegate
@synthesize ih = _ih;

- (instancetype) initWithIhandle:(Ihandle*)ih
{
  self = [super init];
  if (self)
  {
    _ih = ih;
  }
  return self;
}

- (void) dealloc
{
  _ih = NULL;
  [super dealloc];
}

- (void) menuWillOpen:(NSMenu*)menu
{
  if (!_ih) return;

  Icallback cb = IupGetCallback(_ih, "MENUOPEN_CB");
  if (!cb && _ih->parent)
    cb = (Icallback)IupGetCallback(_ih->parent, "MENUOPEN_CB");

  if (cb) cb(_ih);
}

- (void) menuDidClose:(NSMenu*)menu
{
  if (!_ih) return;

  Icallback cb = IupGetCallback(_ih, "MENUCLOSE_CB");
  if (!cb && _ih->parent)
    cb = (Icallback)IupGetCallback(_ih->parent, "MENUCLOSE_CB");

  if (cb) cb(_ih);
}

- (void) menuWillHighlightItem:(NSMenuItem*)item
{
  if (!item) return;

  Ihandle* item_ih = (Ihandle*)objc_getAssociatedObject(item, IHANDLE_ASSOCIATED_OBJ_KEY);
  if (!item_ih) return;

  Icallback cb = IupGetCallback(item_ih, "HIGHLIGHT_CB");
  if (cb) cb(item_ih);
}

@end


@interface IupCocoaMenuItemTarget : NSObject<NSMenuItemValidation>
{
  Ihandle* _ih;
}
@property (nonatomic, assign) Ihandle* ih;
- (instancetype) initWithIhandle:(Ihandle*)ih;
- (void) onMenuItemAction:(id)sender;
- (BOOL) validateMenuItem:(NSMenuItem*)menuItem;
@end

@implementation IupCocoaMenuItemTarget
@synthesize ih = _ih;

- (instancetype) initWithIhandle:(Ihandle*)ih
{
  self = [super init];
  if (self)
  {
    _ih = ih;
  }
  return self;
}

- (void) dealloc
{
  _ih = NULL;
  [super dealloc];
}

- (void) onMenuItemAction:(id)sender
{
  if (!_ih) return;

  if (iupStrEqual(_ih->iclass->name, "submenu"))
    return;

  NSMenuItem* menu_item = (NSMenuItem*)sender;

  if (iupAttribGetBoolean(_ih->parent, "RADIO"))
  {
    cocoaMenuItemUpdateRadioGroup(_ih);
  }
  else if (iupAttribGetBoolean(_ih, "AUTOTOGGLE"))
  {
    NSInteger current_state = [menu_item state];
    BOOL new_state = (current_state != NSControlStateValueOn);

    iupAttribSet(_ih, "VALUE", new_state ? "ON" : "OFF");
    [menu_item setState:new_state ? NSControlStateValueOn : NSControlStateValueOff];

    cocoaMenuUpdateImage(_ih);
  }

  Icallback cb = IupGetCallback(_ih, "ACTION");
  if (cb && cb(_ih) == IUP_CLOSE)
    IupExitLoop();
}

- (BOOL) validateMenuItem:(NSMenuItem*)menuItem
{
  if (!_ih) return YES;

  char* active = cocoaMenuItemGetActiveAttrib(_ih);
  return (BOOL)iupStrBoolean(active);
}

@end

/*******************************************************************************************/
/* Helper Functions                                                                        */
/*******************************************************************************************/

static void cocoaMenuItemUpdateRadioGroup(Ihandle* ih)
{
  if (!ih || !ih->parent) return;
  if (!iupAttribGetBoolean(ih->parent, "RADIO")) return;

  Ihandle* child;

  for (child = ih->parent->firstchild; child; child = child->brother)
  {
    if (iupStrEqual(child->iclass->name, "menuitem") && child->handle)
    {
      BOOL shouldBeOn = (child == ih);
      NSInteger desiredState = shouldBeOn ? NSControlStateValueOn : NSControlStateValueOff;
      [(NSMenuItem*)child->handle setState:desiredState];
      iupAttribSet(child, "VALUE", shouldBeOn ? "ON" : "OFF");
      cocoaMenuUpdateImage(child);
    }
  }
}

static int cocoaMenuSetBgColorAttrib(Ihandle* ih, const char* value)
{
  /* NSMenu has no custom background colour on macOS */
  (void)ih;
  (void)value;
  return 0;
}

static BOOL cocoaMenuContainsQuitItem(NSMenu* menu)
{
  if (!menu) return NO;
  for (NSMenuItem* item in [menu itemArray])
  {
    if ([item action] == @selector(terminate:))
    {
      return YES;
    }
  }
  return NO;
}

static NSMenuItem* cocoaMenuFindTitledItem(NSMenu* menu, NSString* title)
{
  if (!menu || !title) return nil;
  for (NSMenuItem* item in [menu itemArray])
  {
    NSString* itemTitle = [item title];

    if ((!itemTitle || [itemTitle length] == 0) && [item submenu]) {
      itemTitle = [[item submenu] title];
    }

    if (itemTitle && [itemTitle caseInsensitiveCompare:title] == NSOrderedSame)
    {
      return item;
    }
  }
  return nil;
}

static void cocoaMenuUpdateImage(Ihandle* ih)
{
  NSMenuItem* menu_item = (NSMenuItem*)ih->handle;
  if (!menu_item) return;

  int active = iupAttribGetBoolean(ih, "ACTIVE");
  const char* inactive_suffix = active ? NULL : "IMINACTIVE";

  char* icon_name = iupAttribGet(ih, "TITLEIMAGE");
  if (icon_name)
  {
    NSImage* image = (NSImage*)iupImageGetImage(icon_name, ih, 0, inactive_suffix);
    [menu_item setImage:image];
  }
  else
  {
    if (iupStrEqual(ih->iclass->name, "submenu"))
    {
      char* image_name = iupAttribGet(ih, "IMAGE");
      if (image_name)
      {
        NSImage* image = (NSImage*)iupImageGetImage(image_name, ih, 0, inactive_suffix);
        [menu_item setImage:image];
      }
      else
      {
        [menu_item setImage:nil];
      }
    }
    else
    {
      [menu_item setImage:nil];
    }
  }

  if (iupStrEqual(ih->iclass->name, "menuitem"))
  {
    char* image_off = iupAttribGet(ih, "IMAGE");
    char* image_on = iupAttribGet(ih, "IMPRESS");

    if (image_off || image_on)
    {
      NSImage* ns_image_off = nil;
      if (image_off)
      {
        ns_image_off = (NSImage*)iupImageGetImage(image_off, ih, 0, inactive_suffix);
      }

      NSImage* ns_image_on = nil;
      if (image_on)
      {
        ns_image_on = (NSImage*)iupImageGetImage(image_on, ih, 0, inactive_suffix);
      }
      else if (image_off)
      {
        ns_image_on = ns_image_off;
      }

      [menu_item setOffStateImage:ns_image_off];
      [menu_item setOnStateImage:ns_image_on];
    }
    else if (iupAttribGetBoolean(ih, "HIDEMARK") && !iupAttribGetBoolean(ih->parent, "RADIO"))
    {
      [menu_item setOnStateImage:nil];
      [menu_item setOffStateImage:nil];
      [menu_item setMixedStateImage:nil];
    }
    else
    {
      NSImage* checkmark = [NSImage imageNamed:NSImageNameMenuOnStateTemplate];
      if (checkmark)
      {
        [menu_item setOnStateImage:checkmark];
      }
      [menu_item setOffStateImage:nil];

      NSImage* mixedmark = [NSImage imageNamed:NSImageNameMenuMixedStateTemplate];
      if (mixedmark)
      {
        [menu_item setMixedStateImage:mixedmark];
      }
    }
  }
}

static void cocoaMenuSetTitle(Ihandle* ih, id handle, const char* value)
{
  if (!handle) return;

  if (!value || value[0] == 0)
  {
    value = "     ";
  }

  char* title_str = iupStrProcessMnemonic(value, NULL, 0);

  NSString* ns_title = nil;
  if (title_str)
  {
    ns_title = iupcocoaStrToNSString(title_str);
  }

  if (!ns_title)
  {
    ns_title = @"";
  }

  if ([handle isKindOfClass:[NSMenuItem class]])
  {
    NSMenuItem* item = (NSMenuItem*)handle;

    IupCocoaFont* iup_font = iupcocoaGetFont(ih);
    NSDictionary* attributes = nil;
    if (iup_font)
    {
      attributes = [iup_font attributeDictionary];
    }

    void (^applyTitle)(NSMenuItem*) = ^(NSMenuItem* targetItem) {
      if (attributes && [attributes count] > 0)
      {
        NSAttributedString* newAttributedTitle = [[NSAttributedString alloc] initWithString:ns_title attributes:attributes];
        [targetItem setAttributedTitle:newAttributedTitle];
        [newAttributedTitle release];
      }
      else
      {
        [targetItem setAttributedTitle:nil];
        [targetItem setTitle:ns_title];
      }
    };

    applyTitle(item);

    NSMenuItem* wrapperItem = (NSMenuItem*)objc_getAssociatedObject(item, MENUBAR_ITEM_WRAPPER_KEY);
    if (wrapperItem)
    {
      applyTitle(wrapperItem);

      NSMenu* submenu = [wrapperItem submenu];
      if (submenu)
      {
        [submenu setTitle:ns_title];
      }
    }
  }
  else if ([handle respondsToSelector:@selector(setTitle:)])
  {
    [handle setTitle:ns_title];
  }

  if (title_str && title_str != value)
    free(title_str);
}

static int cocoaMenuItemSetFontAttrib(Ihandle* ih, const char* value)
{
  if (!iupdrvSetFontAttrib(ih, value))
    return 0;

  NSMenuItem* item = (NSMenuItem*)ih->handle;

  if (!item) return 1;

  char* title = iupAttribGet(ih, "TITLE");
  if (!title) title = "";

  cocoaMenuSetTitle(ih, item, title);

  return 1;
}

/*******************************************************************************************/
/* Driver Functions                                                                        */
/*******************************************************************************************/

#ifdef GNUSTEP
@interface IupGnustepMenuPickObserver : NSObject
@property(nonatomic, assign) BOOL picked;
@end

@implementation IupGnustepMenuPickObserver
- (void)menuWillSendAction:(NSNotification*)note
{
  NSMenuItem* item = [[note userInfo] objectForKey:@"MenuItem"];
  if (![item hasSubmenu])
    _picked = YES;
}
@end

/* GNUstep's popUpMenuPositioningItem only shows the menu, so track it the way popUpContextMenu does */
static void cocoaMenuPopupTransient(NSMenu* menu, NSPoint top_left)
{
  IupGnustepMenuPickObserver* observer = [[IupGnustepMenuPickObserver alloc] init];
  [[NSNotificationCenter defaultCenter] addObserver:observer selector:@selector(menuWillSendAction:) name:NSMenuWillSendActionNotification object:nil];

  NSEvent* current = [NSApp currentEvent];
  NSEventType type = current ? [current type] : NSAppKitDefined;
  BOOL held = type == NSLeftMouseDown || type == NSRightMouseDown || type == NSOtherMouseDown;
  NSDate* start = [NSDate date];
  NSMutableArray* path = [NSMutableArray array];
  NSMutableArray* level_frames = [NSMutableArray array];
  NSMutableArray* submenu_items = [NSMutableArray array];

  for (;;)
  {
    [menu displayTransient];
    NSMenuView* view = (NSMenuView*)[menu menuRepresentation];
    [[view window] setFrameTopLeftPoint:top_left];

    NSMenu* level = menu;
    NSUInteger depth = 0;
    [level_frames removeAllObjects];
    [submenu_items removeAllObjects];
    for (;;)
    {
      /* GNUstep moves the views out of the transient windows when tracking ends, so keep the screen geometry now */
      NSWindow* window = [view window];
      [level_frames addObject:[NSValue valueWithRect:[window frame]]];
      NSInteger count = [level numberOfItems];
      for (NSInteger i = 0; i < count; i++)
      {
        if (![[level itemAtIndex:i] hasSubmenu])
          continue;
        NSRect rect = [view convertRect:[view rectOfItemAtIndex:i] toView:nil];
        rect.origin = [window convertBaseToScreen:rect.origin];
        [submenu_items addObject:@[@(depth), @(i), [NSValue valueWithRect:rect]]];
      }

      if (depth >= [path count])
        break;
      NSInteger index = [[path objectAtIndex:depth] integerValue];
      [view setHighlightedItemIndex:index];
      [view attachSubmenuForItemAtIndex:index];
      level = [[level itemAtIndex:index] submenu];
      view = (NSMenuView*)[level menuRepresentation];
      depth++;
    }

    NSEvent* event = [NSEvent mouseEventWithType:held ? type : NSLeftMouseDown
                                        location:[[view window] mouseLocationOutsideOfEventStream]
                                   modifierFlags:0
                                       timestamp:0
                                    windowNumber:[[view window] windowNumber]
                                         context:nil
                                     eventNumber:0
                                      clickCount:1
                                        pressure:1.0];
    [view mouseDown:event];
    [menu closeTransient];

    if (observer.picked)
      break;

    /* a press that opened the menu and let go at once leaves it open for the next click, as elsewhere */
    if (held && [[NSDate date] timeIntervalSinceDate:start] <= 0.4)
    {
      held = NO;
      continue;
    }
    held = NO;

    /* a click on a submenu item ends GNUstep's tracking; reopen with that submenu attached */
    NSPoint location = [NSEvent mouseLocation];
    NSInteger hit_depth = (NSInteger)[level_frames count] - 1;
    while (hit_depth >= 0 && !NSPointInRect(location, [[level_frames objectAtIndex:(NSUInteger)hit_depth] rectValue]))
      hit_depth--;

    BOOL reopen = NO;
    for (NSArray* entry in submenu_items)
    {
      if ([[entry objectAtIndex:0] integerValue] == hit_depth && NSPointInRect(location, [[entry objectAtIndex:2] rectValue]))
      {
        [path removeObjectsInRange:NSMakeRange((NSUInteger)hit_depth, [path count] - (NSUInteger)hit_depth)];
        [path addObject:[entry objectAtIndex:1]];
        reopen = YES;
        break;
      }
    }
    if (!reopen)
      break;
  }

  [[NSNotificationCenter defaultCenter] removeObserver:observer];
  [observer release];
}
#endif

IUP_SDK_API int iupdrvMenuPopup(Ihandle* ih, int x, int y)
{
  NSMenu* menu = (NSMenu*)ih->handle;
  if (!menu) {
    return IUP_ERROR;
  }

  NSPoint location = NSMakePoint(x, iupcocoaComputeCartesianScreenHeightFromIup(y));

  char* align_value = iupAttribGet(ih, "POPUPALIGN");
  if (align_value)
  {
    char value1[30], value2[30];
    iupStrToStrStr(align_value, value1, sizeof(value1), value2, sizeof(value2), ':');

    NSSize menu_size = [menu size];

    if (iupStrEqualNoCase(value1, "ARIGHT"))
      location.x -= menu_size.width;
    else if (iupStrEqualNoCase(value1, "ACENTER"))
      location.x -= menu_size.width / 2;

    if (iupStrEqualNoCase(value2, "ABOTTOM"))
      location.y += menu_size.height;
    else if (iupStrEqualNoCase(value2, "ACENTER"))
      location.y += menu_size.height / 2;
  }

#ifdef GNUSTEP
  cocoaMenuPopupTransient(menu, location);
#else
  [menu popUpMenuPositioningItem:nil atLocation:location inView:nil];
#endif

  return IUP_NOERROR;
}

IUP_SDK_API int iupdrvMenuGetMenuBarSize(Ihandle* ih)
{
  (void)ih;
  /* Standard macOS menu bar height approximation. */
  return 24;
}

/*******************************************************************************************/
/* Application Menu Functions                                                              */
/*******************************************************************************************/

static NSString* cocoaMenuAppName(void)
{
  NSString* app_name = [[NSProcessInfo processInfo] processName];
  if (!app_name || [app_name length] == 0) app_name = @"Application";
  return app_name;
}

/* macOS draws the application name in place of these titles, GNUstep shows them */
static void cocoaMenuCreateAppMenu(NSMenu* main_menu)
{
  NSString* app_name = cocoaMenuAppName();

  NSMenuItem* app_item = [[NSMenuItem alloc] initWithTitle:app_name action:nil keyEquivalent:@""];
  NSMenu* app_menu = [[NSMenu alloc] initWithTitle:app_name];

  [app_menu addItemWithTitle:[NSString stringWithFormat:@"About %@", app_name] action:@selector(orderFrontStandardAboutPanel:) keyEquivalent:@""];

  [app_menu addItem:[NSMenuItem separatorItem]];

  NSMenuItem* services_item = (NSMenuItem*)[app_menu addItemWithTitle:@"Services" action:nil keyEquivalent:@""];
  NSMenu* services_menu = [[NSMenu alloc] initWithTitle:@"Services"];
  [services_item setSubmenu:services_menu];
  [[NSApplication sharedApplication] setServicesMenu:services_menu];
  [services_menu release];

  [app_menu addItem:[NSMenuItem separatorItem]];

  [app_menu addItemWithTitle:[NSString stringWithFormat:@"Hide %@", app_name] action:@selector(hide:) keyEquivalent:@"h"];

  NSMenuItem* hide_others = (NSMenuItem*)[app_menu addItemWithTitle:@"Hide Others" action:@selector(hideOtherApplications:) keyEquivalent:@"h"];
  [hide_others setKeyEquivalentModifierMask: NSEventModifierFlagCommand | NSEventModifierFlagOption];

  [app_menu addItemWithTitle:@"Show All" action:@selector(unhideAllApplications:) keyEquivalent:@""];

  [app_menu addItem:[NSMenuItem separatorItem]];

  [app_menu addItemWithTitle:[NSString stringWithFormat:@"Quit %@", app_name] action:@selector(terminate:) keyEquivalent:@"q"];

  [app_item setSubmenu:app_menu];
  [main_menu insertItem:app_item atIndex:0];

  [app_menu release];
  [app_item release];
}

static void cocoaMenuCreateFileMenu(NSMenu* main_menu)
{
  NSMenuItem* file_item = [[NSMenuItem alloc] initWithTitle:@"File" action:nil keyEquivalent:@""];
  NSMenu* file_menu = [[NSMenu alloc] initWithTitle:@"File"];

  [file_menu addItemWithTitle:@"New" action:@selector(newDocument:) keyEquivalent:@"n"];
  [file_menu addItemWithTitle:@"Open..." action:@selector(openDocument:) keyEquivalent:@"o"];
  [file_menu addItem:[NSMenuItem separatorItem]];
  [file_menu addItemWithTitle:@"Close" action:@selector(performClose:) keyEquivalent:@"w"];
  [file_menu addItemWithTitle:@"Save..." action:@selector(saveDocument:) keyEquivalent:@"s"];

  [file_item setSubmenu:file_menu];
  [main_menu addItem:file_item];

  [file_menu release];
  [file_item release];
}

static void cocoaMenuCreateEditMenu(NSMenu* main_menu)
{
  NSMenuItem* edit_item = [[NSMenuItem alloc] initWithTitle:@"Edit" action:nil keyEquivalent:@""];
  NSMenu* edit_menu = [[NSMenu alloc] initWithTitle:@"Edit"];

  [edit_menu addItemWithTitle:@"Undo" action:@selector(undo:) keyEquivalent:@"z"];
  [edit_menu addItemWithTitle:@"Redo" action:@selector(redo:) keyEquivalent:@"Z"];
  [edit_menu addItem:[NSMenuItem separatorItem]];
  [edit_menu addItemWithTitle:@"Cut" action:@selector(cut:) keyEquivalent:@"x"];
  [edit_menu addItemWithTitle:@"Copy" action:@selector(copy:) keyEquivalent:@"c"];
  [edit_menu addItemWithTitle:@"Paste" action:@selector(paste:) keyEquivalent:@"v"];
  [edit_menu addItemWithTitle:@"Select All" action:@selector(selectAll:) keyEquivalent:@"a"];

  [edit_item setSubmenu:edit_menu];
  [main_menu addItem:edit_item];

  [edit_menu release];
  [edit_item release];
}

static void cocoaMenuCreateWindowMenu(NSMenu* main_menu)
{
  NSMenuItem* window_item = [[NSMenuItem alloc] initWithTitle:@"Window" action:nil keyEquivalent:@""];
  NSMenu* window_menu = [[NSMenu alloc] initWithTitle:@"Window"];

  [window_menu addItemWithTitle:@"Minimize" action:@selector(performMiniaturize:) keyEquivalent:@"m"];
  [window_menu addItemWithTitle:@"Zoom" action:@selector(performZoom:) keyEquivalent:@""];
  [window_menu addItem:[NSMenuItem separatorItem]];
  [window_menu addItemWithTitle:@"Bring All to Front" action:@selector(arrangeInFront:) keyEquivalent:@""];

  [window_item setSubmenu:window_menu];
  [main_menu addItem:window_item];

  [window_menu release];
  [window_item release];
}

static void cocoaMenuCreateHelpMenu(NSMenu* main_menu)
{
  NSMenuItem* help_item = [[NSMenuItem alloc] initWithTitle:@"Help" action:nil keyEquivalent:@""];
  NSMenu* help_menu = [[NSMenu alloc] initWithTitle:@"Help"];

  [help_menu addItemWithTitle:[NSString stringWithFormat:@"%@ Help", cocoaMenuAppName()] action:@selector(showHelp:) keyEquivalent:@"?"];

  [help_item setSubmenu:help_menu];
  [main_menu addItem:help_item];

  [help_menu release];
  [help_item release];
}

static void cocoaMenuSetWindowsMenu(NSMenu* menu)
{
#ifdef GNUSTEP
  /* GNUstep -setWindowsMenu: removes the window items of the old menu while iterating a stale count */
  NSMenu* old = [[NSApplication sharedApplication] windowsMenu];
  if (old && old != menu)
  {
    NSArray* items = [[[old itemArray] copy] autorelease];
    for (NSMenuItem* item in items)
    {
      if ([[item target] isKindOfClass:[NSWindow class]])
        [old removeItem:item];
    }
  }
#endif
  [[NSApplication sharedApplication] setWindowsMenu:menu];
}

static void cocoaMenuSynchronizeStandardMenus(NSMenu* menuBar)
{
  if (!menuBar) {
    cocoaMenuSetWindowsMenu(nil);
    [[NSApplication sharedApplication] setHelpMenu:nil];
    return;
  }

  NSMenuItem* windowItem = cocoaMenuFindTitledItem(menuBar, @"Window");
  if (windowItem && [windowItem hasSubmenu]) {
    cocoaMenuSetWindowsMenu([windowItem submenu]);
  } else {
    cocoaMenuSetWindowsMenu(nil);
  }

  NSMenuItem* helpItem = cocoaMenuFindTitledItem(menuBar, @"Help");
  if (helpItem && [helpItem hasSubmenu]) {
    [[NSApplication sharedApplication] setHelpMenu:[helpItem submenu]];
  } else {
    [[NSApplication sharedApplication] setHelpMenu:nil];
  }
}

IUP_DRV_API void iupcocoaEnsureDefaultApplicationMenu(void)
{
  if (s_defaultApplicationMenu == nil)
  {
    s_defaultApplicationMenu = [[NSMenu alloc] initWithTitle:cocoaMenuAppName()];
    [s_defaultApplicationMenu setAutoenablesItems:NO];

    if (s_defaultApplicationMenu)
    {
      cocoaMenuCreateAppMenu(s_defaultApplicationMenu);
      cocoaMenuCreateFileMenu(s_defaultApplicationMenu);
      cocoaMenuCreateEditMenu(s_defaultApplicationMenu);
      cocoaMenuCreateWindowMenu(s_defaultApplicationMenu);
      cocoaMenuCreateHelpMenu(s_defaultApplicationMenu);
    }
  }

  if ([[NSApplication sharedApplication] mainMenu] == nil)
  {
    if (s_defaultApplicationMenu)
    {
      cocoaMenuSynchronizeStandardMenus(s_defaultApplicationMenu);
      [[NSApplication sharedApplication] setMainMenu:s_defaultApplicationMenu];
    }
  }
}

IUP_DRV_API Ihandle* iupcocoaMenuGetApplicationMenu(void)
{
  return s_currentIupApplicationMenu;
}

IUP_DRV_API int iupcocoaMenuIsApplicationBar(Ihandle* ih)
{
  int result = (ih != NULL && ih == s_currentIupApplicationMenu);
  return result;
}

IUP_DRV_API void iupcocoaMenuCleanupApplicationMenu(void)
{
  s_currentIupApplicationMenu = NULL;

  if (s_defaultApplicationMenu)
  {
    if ([[NSApplication sharedApplication] mainMenu] == s_defaultApplicationMenu)
    {
      [[NSApplication sharedApplication] setMainMenu:nil];
    }
    [s_defaultApplicationMenu release];
    s_defaultApplicationMenu = nil;
  }
}

#ifndef GNUSTEP
static void cocoaMenuSyncAppMenuProxy(NSMenuItem* item)
{
  NSMenuItem* proxy = (NSMenuItem*)objc_getAssociatedObject(item, APPMENU_PROXY_KEY);
  if (!proxy)
    return;

  [proxy setTitle:[item title]];
  [proxy setEnabled:[item isEnabled]];
  if ([[item keyEquivalent] length] > 0)
  {
    [proxy setKeyEquivalent:[item keyEquivalent]];
    [proxy setKeyEquivalentModifierMask:[item keyEquivalentModifierMask]];
  }
  else if ([proxy tag] == COCOA_APPMENU_PREFS_TAG)
  {
    [proxy setKeyEquivalent:@","];
    [proxy setKeyEquivalentModifierMask:NSEventModifierFlagCommand];
  }
  else
    [proxy setKeyEquivalent:@""];
}

static void cocoaMenuRestoreStandardAbout(NSMenuItem* about)
{
  [about setTitle:[NSString stringWithFormat:@"About %@", cocoaMenuAppName()]];
  [about setTarget:nil];
  [about setAction:@selector(orderFrontStandardAboutPanel:)];
  [about setKeyEquivalent:@""];
  [about setEnabled:YES];
}

static void cocoaMenuRemovePrefsProxy(NSMenu* app_menu)
{
  NSInteger index = [app_menu indexOfItemWithTag:COCOA_APPMENU_PREFS_TAG];
  if (index >= 0)
    [app_menu removeItemAtIndex:index];
  index = [app_menu indexOfItemWithTag:COCOA_APPMENU_PREFS_TAG + 1];
  if (index >= 0)
    [app_menu removeItemAtIndex:index];
}

static void cocoaMenuDetachAppMenuProxy(NSMenuItem* item)
{
  NSMenuItem* proxy = (NSMenuItem*)objc_getAssociatedObject(item, APPMENU_PROXY_KEY);
  if (!proxy)
    return;

  objc_setAssociatedObject(item, APPMENU_PROXY_KEY, nil, OBJC_ASSOCIATION_ASSIGN);
  [item setHidden:NO];

  if ([proxy tag] == COCOA_APPMENU_PREFS_TAG)
  {
    NSMenu* app_menu = [proxy menu];
    [proxy setTarget:nil];
    if (app_menu)
      cocoaMenuRemovePrefsProxy(app_menu);
  }
  else
    cocoaMenuRestoreStandardAbout(proxy);
}

static Ihandle* cocoaMenuFindAppMenuRole(Ihandle* ih, const char* role)
{
  Ihandle* child;
  for (child = ih->firstchild; child; child = child->brother)
  {
    Ihandle* found;
    if (iupStrEqualNoCase(iupAttribGet(child, "APPMENU"), role) && child->handle)
      return child;
    found = cocoaMenuFindAppMenuRole(child, role);
    if (found)
      return found;
  }
  return NULL;
}

static void cocoaMenuApplyAppMenuRoles(Ihandle* menubar)
{
  NSMenu* bar = (NSMenu*)menubar->handle;
  NSMenu* app_menu = ([bar numberOfItems] > 0) ? [[bar itemAtIndex:0] submenu] : nil;
  Ihandle* about;
  Ihandle* prefs;
  NSMenuItem* std_about;
  NSInteger prefs_index;

  if (!app_menu || [app_menu numberOfItems] == 0)
    return;

  about = cocoaMenuFindAppMenuRole(menubar, "ABOUT");
  prefs = cocoaMenuFindAppMenuRole(menubar, "PREFERENCES");
  std_about = [app_menu itemAtIndex:0];

  if (about)
  {
    NSMenuItem* item = (NSMenuItem*)about->handle;
    [std_about setTarget:[item target]];
    [std_about setAction:@selector(onMenuItemAction:)];
    [item setHidden:YES];
    objc_setAssociatedObject(item, APPMENU_PROXY_KEY, std_about, OBJC_ASSOCIATION_ASSIGN);
    cocoaMenuSyncAppMenuProxy(item);
  }
  else
    cocoaMenuRestoreStandardAbout(std_about);

  prefs_index = [app_menu indexOfItemWithTag:COCOA_APPMENU_PREFS_TAG];
  if (prefs)
  {
    NSMenuItem* item = (NSMenuItem*)prefs->handle;
    NSMenuItem* proxy;
    if (prefs_index < 0)
    {
      NSMenuItem* separator = [NSMenuItem separatorItem];
      [separator setTag:COCOA_APPMENU_PREFS_TAG + 1];
      [app_menu insertItem:separator atIndex:1];
      proxy = [[NSMenuItem alloc] initWithTitle:@"" action:@selector(onMenuItemAction:) keyEquivalent:@""];
      [proxy setTag:COCOA_APPMENU_PREFS_TAG];
      [app_menu insertItem:proxy atIndex:2];
      [proxy release];
    }
    else
      proxy = [app_menu itemAtIndex:prefs_index];
    [proxy setTarget:[item target]];
    [item setHidden:YES];
    objc_setAssociatedObject(item, APPMENU_PROXY_KEY, proxy, OBJC_ASSOCIATION_ASSIGN);
    cocoaMenuSyncAppMenuProxy(item);
  }
  else if (prefs_index >= 0)
    cocoaMenuRemovePrefsProxy(app_menu);
}
#endif

IUP_DRV_API void iupcocoaMenuSetApplicationMenu(Ihandle* ih)
{
  if (ih && s_currentIupApplicationMenu == ih) {
    return;
  }

  if (!ih)
  {
    iupcocoaEnsureDefaultApplicationMenu();
    if ([[NSApplication sharedApplication] mainMenu] != s_defaultApplicationMenu)
    {
      cocoaMenuSynchronizeStandardMenus(s_defaultApplicationMenu);
      [[NSApplication sharedApplication] setMainMenu:s_defaultApplicationMenu];
    }
    s_currentIupApplicationMenu = NULL;
    return;
  }

  if (!ih->handle) {
    IupMap(ih);
  }

  if (ih->handle && [(id)ih->handle isKindOfClass:[NSMenu class]])
  {
    NSMenu* menu = (NSMenu*)ih->handle;

    NSMenuItem* appMenuItem = ([menu numberOfItems] > 0) ? [menu itemAtIndex:0] : nil;
    if (!appMenuItem || ![appMenuItem hasSubmenu] || !cocoaMenuContainsQuitItem([appMenuItem submenu]))
    {
      cocoaMenuCreateAppMenu(menu);
    }

    if (!cocoaMenuFindTitledItem(menu, @"Window"))
    {
      cocoaMenuCreateWindowMenu(menu);
    }

    if (!cocoaMenuFindTitledItem(menu, @"Help"))
    {
      cocoaMenuCreateHelpMenu(menu);
    }

    cocoaMenuSynchronizeStandardMenus(menu);
#ifndef GNUSTEP
    cocoaMenuApplyAppMenuRoles(ih);
#endif

#ifdef GNUSTEP
    NSMenu* old_menu = [[NSApplication sharedApplication] mainMenu];
#endif
    [[NSApplication sharedApplication] setMainMenu:menu];
    s_currentIupApplicationMenu = ih;

#ifdef GNUSTEP
    /* GNUstep menus are windows; -[NSMenu setMain:NO] only lowers the level, so order it out */
    if (old_menu && old_menu != menu && [[old_menu window] isVisible])
      [[old_menu window] orderOut:nil];
    if (s_defaultApplicationMenu && s_defaultApplicationMenu != menu)
    {
      NSWindow* default_win = [s_defaultApplicationMenu window];
      if ([default_win isVisible])
        [default_win orderOut:nil];
    }
#endif
  }
  else {
    iupcocoaMenuSetApplicationMenu(NULL);
  }
}

/*******************************************************************************************/
/* MENU (IupMenu)                                                                          */
/*******************************************************************************************/

static int cocoaMenuMapMethod(Ihandle* ih)
{
  NSMenu* menu = nil;

  if (iupMenuIsMenuBar(ih))
  {
    menu = [[NSMenu alloc] initWithTitle:cocoaMenuAppName()];
    if (!menu) return IUP_ERROR;
    [menu setAutoenablesItems:NO];
    ih->handle = menu;

    if ([menu numberOfItems] == 0 || ![[menu itemAtIndex:0] hasSubmenu] || !cocoaMenuContainsQuitItem([[menu itemAtIndex:0] submenu]))
    {
      cocoaMenuCreateAppMenu(menu);
    }
  }
  else
  {
    menu = [[NSMenu alloc] initWithTitle:@""];
    if (!menu) return IUP_ERROR;
    ih->handle = menu;

    if (ih->parent)
    {
      if (!ih->parent->handle)
      {
        [menu release];
        ih->handle = NULL;
        return IUP_ERROR;
      }

      NSMenuItem* parent_item = (NSMenuItem*)ih->parent->handle;
      if ([parent_item isKindOfClass:[NSMenuItem class]])
      {
        [parent_item setSubmenu:menu];
        [menu setTitle:[parent_item title]];
      }
      else
      {
        [menu release];
        ih->handle = NULL;
        return IUP_ERROR;
      }
    }
  }

  IupCocoaMenuDelegate* delegate = [[IupCocoaMenuDelegate alloc] initWithIhandle:ih];
  [menu setDelegate:delegate];

  objc_setAssociatedObject(menu, MENU_DELEGATE_ASSOCIATED_OBJ_KEY, delegate, OBJC_ASSOCIATION_RETAIN);
  [delegate release];

  objc_setAssociatedObject(menu, IHANDLE_ASSOCIATED_OBJ_KEY, (id)ih, OBJC_ASSOCIATION_ASSIGN);

  if (iupMenuIsMenuBar(ih) && ih->parent->handle && [(NSWindow*)ih->parent->handle isKeyWindow])
    iupcocoaMenuSetApplicationMenu(ih);

  return IUP_NOERROR;
}

static void cocoaMenuUnMapMethod(Ihandle* ih)
{
  if (iupcocoaMenuIsApplicationBar(ih))
  {
    iupcocoaMenuSetApplicationMenu(NULL);
  }

  NSMenu* menu = (NSMenu*)ih->handle;
  if (!menu) return;

  if (iupMenuIsMenuBar(ih))
  {
    ih->parent = NULL;
  }

  [menu setDelegate:nil];
  objc_setAssociatedObject(menu, MENU_DELEGATE_ASSOCIATED_OBJ_KEY, nil, OBJC_ASSOCIATION_RETAIN);
  objc_setAssociatedObject(menu, IHANDLE_ASSOCIATED_OBJ_KEY, nil, OBJC_ASSOCIATION_ASSIGN);

  if (!iupMenuIsMenuBar(ih) && ih->parent && ih->parent->handle)
  {
    NSMenuItem* parent_item = (NSMenuItem*)ih->parent->handle;
    if ([parent_item isKindOfClass:[NSMenuItem class]] && [parent_item submenu] == menu)
    {
      [parent_item setSubmenu:nil];
    }
  }

  [menu release];
  ih->handle = NULL;
}

IUP_SDK_API void iupdrvMenuInitClass(Iclass* ic)
{
  ic->Map = cocoaMenuMapMethod;
  ic->UnMap = cocoaMenuUnMapMethod;
  iupClassRegisterAttribute(ic, "FONT", NULL, NULL, IUPAF_SAMEASSYSTEM, "DEFAULTFONT", IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "BGCOLOR", NULL, cocoaMenuSetBgColorAttrib, IUPAF_SAMEASSYSTEM, "DLGBGCOLOR", IUPAF_DEFAULT);
}

/*******************************************************************************************/
/* SEPARATOR (IupMenuSeparator)                                                                */
/*******************************************************************************************/

static int cocoaMenuSeparatorMapMethod(Ihandle* ih)
{
  if (!ih->parent || !ih->parent->handle)
    return IUP_ERROR;

  NSMenu* parent_menu = (NSMenu*)ih->parent->handle;
  if (![parent_menu isKindOfClass:[NSMenu class]])
    return IUP_ERROR;

  NSMenuItem* item = (NSMenuItem*)[NSMenuItem separatorItem];
  [item retain]; /* Retain it because ih->handle owns it. */
  ih->handle = item;
  ih->serial = iupMenuGetChildId(ih);
  [item setTag:ih->serial];

  int pos = IupGetChildPos(ih->parent, ih);
  if (iupMenuIsMenuBar(ih->parent))
  {
    pos++;
  }

  [parent_menu insertItem:item atIndex:pos];
  objc_setAssociatedObject(item, IHANDLE_ASSOCIATED_OBJ_KEY, (id)ih, OBJC_ASSOCIATION_ASSIGN);
  return IUP_NOERROR;
}

static void cocoaMenuSeparatorUnMapMethod(Ihandle* ih)
{
  NSMenuItem* item = (NSMenuItem*)ih->handle;
  if (!item) return;
  NSMenu* parent_menu = [item menu];
  if (parent_menu)
    [parent_menu removeItem:item];
  objc_setAssociatedObject(item, IHANDLE_ASSOCIATED_OBJ_KEY, nil, OBJC_ASSOCIATION_ASSIGN);
  [item release];
  ih->handle = NULL;
}

IUP_SDK_API void iupdrvMenuSeparatorInitClass(Iclass* ic)
{
  ic->Map = cocoaMenuSeparatorMapMethod;
  ic->UnMap = cocoaMenuSeparatorUnMapMethod;
}

/*******************************************************************************************/
/* ITEM (IupMenuItem)                                                                          */
/*******************************************************************************************/

static void cocoaMenuItemSetShortcut(NSMenuItem* item, int code)
{
  int base = iup_XkeyBase(code);
  NSUInteger mask = 0;
  unichar ch = 0;

  if (!item) return;

  if (base >= K_F1 && base <= K_F20)
    ch = (unichar)(NSF1FunctionKey + (base - K_F1));
  else switch (base)
  {
  case 0: break;
  case K_ESC:  ch = 0x1B; break;
  case K_TAB:  ch = '\t'; break;
  case K_CR:   ch = '\r'; break;
  case K_BS:   ch = NSBackspaceCharacter; break;
  case K_DEL:  ch = NSDeleteFunctionKey; break;
  case K_INS:  ch = NSInsertFunctionKey; break;
  case K_HOME: ch = NSHomeFunctionKey; break;
  case K_END:  ch = NSEndFunctionKey; break;
  case K_PGUP: ch = NSPageUpFunctionKey; break;
  case K_PGDN: ch = NSPageDownFunctionKey; break;
  case K_LEFT: ch = NSLeftArrowFunctionKey; break;
  case K_RIGHT: ch = NSRightArrowFunctionKey; break;
  case K_UP:   ch = NSUpArrowFunctionKey; break;
  case K_DOWN: ch = NSDownArrowFunctionKey; break;
  default:
    if (base >= K_SP && base < 127)
      ch = (unichar)(iup_isShiftXkey(code) ? iup_toupper(base) : iup_tolower(base));
    break;
  }

  if (!ch)
  {
    [item setKeyEquivalent:@""];
    [item setKeyEquivalentModifierMask:0];
    return;
  }

  if (iup_isCtrlXkey(code) || iup_isSysXkey(code)) mask |= NSEventModifierFlagCommand;
  if (iup_isShiftXkey(code)) mask |= NSEventModifierFlagShift;
  if (iup_isAltXkey(code)) mask |= NSEventModifierFlagOption;

  [item setKeyEquivalent:[NSString stringWithCharacters:&ch length:1]];
  [item setKeyEquivalentModifierMask:mask];
}

static int cocoaMenuItemSetTitleAttrib(Ihandle* ih, const char* value)
{
    NSMenuItem* item = (NSMenuItem*)ih->handle;
    if (!item) return 0;

    if (!value) value = "";

    const char* tab_pos = strchr(value, '\t');
    char* title_part = iupStrDup(value);

    if (tab_pos)
        title_part[tab_pos - value] = '\0';

    cocoaMenuSetTitle(ih, item, title_part);
    free(title_part);

    cocoaMenuItemSetShortcut(item, IupGetDialog(ih) ? iupMenuGetAccel(value) : 0);
#ifndef GNUSTEP
    cocoaMenuSyncAppMenuProxy(item);
#endif

    return 1;
}

static int cocoaMenuItemSetValueAttrib(Ihandle* ih, const char* value)
{
  NSMenuItem* item = (NSMenuItem*)ih->handle;
  if (!item) return 0;

  if (iupAttribGetBoolean(ih->parent, "RADIO"))
  {
    cocoaMenuItemUpdateRadioGroup(ih);
  }
  else
  {
    BOOL desired_checked = iupStrBoolean(value);
    NSInteger desiredState = desired_checked ? NSControlStateValueOn : NSControlStateValueOff;
    [item setState:desiredState];
    iupAttribSet(ih, "VALUE", desired_checked ? "ON" : "OFF");
    cocoaMenuUpdateImage(ih);
  }

  return 1;
}

static char* cocoaMenuItemGetValueAttrib(Ihandle* ih)
{
  NSMenuItem* item = (NSMenuItem*)ih->handle;
  if (!item) return "OFF";
  return iupStrReturnChecked([item state] == NSControlStateValueOn);
}

static int cocoaMenuItemSetActiveAttrib(Ihandle* ih, const char* value)
{
  NSMenuItem* item = (NSMenuItem*)ih->handle;
  if (!item) return 0;

  iupBaseSetActiveAttrib(ih, value);

  BOOL enabled = (BOOL)iupStrBoolean(value);
  [item setEnabled:enabled];
#ifndef GNUSTEP
  cocoaMenuSyncAppMenuProxy(item);
#endif

  cocoaMenuUpdateImage(ih);
  return 1;
}

#ifndef GNUSTEP
static int cocoaMenuItemSetAppMenuAttrib(Ihandle* ih, const char* value)
{
  Ihandle* menubar = ih->parent;
  if (iupAttribGet(ih, "APPMENU") != value)
    iupAttribSetStr(ih, "APPMENU", value);

  if (!value)
    cocoaMenuDetachAppMenuProxy((NSMenuItem*)ih->handle);

  while (menubar && menubar->parent && menubar->parent->iclass->nativetype != IUP_TYPEDIALOG)
    menubar = menubar->parent;
  if (menubar && menubar == s_currentIupApplicationMenu)
    cocoaMenuApplyAppMenuRoles(menubar);
  return 1;
}
#endif

static char* cocoaMenuItemGetActiveAttrib(Ihandle* ih)
{
  NSMenuItem* item = (NSMenuItem*)ih->handle;
  if (!item)
    return iupBaseGetActiveAttrib(ih);

  return iupStrReturnBoolean([item isEnabled]);
}

static int cocoaMenuItemSetImageAttrib(Ihandle* ih, const char* value)
{
  (void)value;
  cocoaMenuUpdateImage(ih);
  return 1;
}

static int cocoaMenuItemSetHideMarkAttrib(Ihandle* ih, const char* value)
{
  (void)value;
  cocoaMenuUpdateImage(ih);
  return 1;
}

static int cocoaMenuItemMapMethod(Ihandle* ih)
{
  if (!ih->parent || !ih->parent->handle) return IUP_ERROR;
  NSMenu* parent_menu = (NSMenu*)ih->parent->handle;
  if (![parent_menu isKindOfClass:[NSMenu class]]) return IUP_ERROR;

  BOOL isMenuBar = iupMenuIsMenuBar(ih->parent);
  NSMenu* insertionMenu = parent_menu;
  NSMenuItem* menuBarWrapperItem = nil;

  if (isMenuBar)
  {
    menuBarWrapperItem = [[NSMenuItem alloc] initWithTitle:@"" action:nil keyEquivalent:@""];
    NSMenu* submenu = [[NSMenu alloc] initWithTitle:@""];
    [menuBarWrapperItem setSubmenu:submenu];
    [submenu release];
    insertionMenu = submenu;
  }

  NSMenuItem* item = [[NSMenuItem alloc] initWithTitle:@"" action:@selector(onMenuItemAction:) keyEquivalent:@""];
  ih->handle = item;
  ih->serial = iupMenuGetChildId(ih);

  IupCocoaMenuItemTarget* target = [[IupCocoaMenuItemTarget alloc] initWithIhandle:ih];
  [item setTarget:target];
  [item setTag:ih->serial];
  objc_setAssociatedObject(item, MENUITEM_TARGET_ASSOCIATED_OBJ_KEY, target, OBJC_ASSOCIATION_RETAIN);
  objc_setAssociatedObject(item, IHANDLE_ASSOCIATED_OBJ_KEY, (id)ih, OBJC_ASSOCIATION_ASSIGN);
  [target release];

  if (isMenuBar)
  {
    objc_setAssociatedObject(item, MENUBAR_ITEM_WRAPPER_KEY, menuBarWrapperItem, OBJC_ASSOCIATION_RETAIN);
    int pos = IupGetChildPos(ih->parent, ih) + 1;
    [parent_menu insertItem:menuBarWrapperItem atIndex:pos];
    [menuBarWrapperItem release];
    [insertionMenu insertItem:item atIndex:0];
  }
  else
  {
    int pos = IupGetChildPos(ih->parent, ih);
    [insertionMenu insertItem:item atIndex:pos];
  }
  return IUP_NOERROR;
}

static void cocoaMenuItemUnMapMethod(Ihandle* ih)
{
  NSMenuItem* item = (NSMenuItem*)ih->handle;
  if (!item) return;

#ifndef GNUSTEP
  cocoaMenuDetachAppMenuProxy(item);
#endif

  NSMenuItem* menuBarWrapperItem = (NSMenuItem*)objc_getAssociatedObject(item, MENUBAR_ITEM_WRAPPER_KEY);
  if (menuBarWrapperItem)
  {
    [[menuBarWrapperItem menu] removeItem:menuBarWrapperItem];
    [[item menu] removeItem:item];
    objc_setAssociatedObject(item, MENUBAR_ITEM_WRAPPER_KEY, nil, OBJC_ASSOCIATION_RETAIN);
  }
  else
  {
    [[item menu] removeItem:item];
  }

  [item setTarget:nil];
  objc_setAssociatedObject(item, MENUITEM_TARGET_ASSOCIATED_OBJ_KEY, nil, OBJC_ASSOCIATION_RETAIN);
  objc_setAssociatedObject(item, IHANDLE_ASSOCIATED_OBJ_KEY, nil, OBJC_ASSOCIATION_ASSIGN);
  [item release];
  ih->handle = NULL;
}

IUP_SDK_API void iupdrvMenuItemInitClass(Iclass* ic)
{
  ic->Map = cocoaMenuItemMapMethod;
  ic->UnMap = cocoaMenuItemUnMapMethod;
  iupClassRegisterAttribute(ic, "TITLE", NULL, cocoaMenuItemSetTitleAttrib, NULL, NULL, IUPAF_NO_DEFAULTVALUE|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "VALUE", cocoaMenuItemGetValueAttrib, cocoaMenuItemSetValueAttrib, NULL, NULL, IUPAF_NO_DEFAULTVALUE|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FONT", NULL, cocoaMenuItemSetFontAttrib, IUPAF_SAMEASSYSTEM, "DEFAULTFONT", IUPAF_NOT_MAPPED);
  iupClassRegisterAttribute(ic, "ACTIVE", cocoaMenuItemGetActiveAttrib, cocoaMenuItemSetActiveAttrib, IUPAF_SAMEASSYSTEM, "YES", IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "BGCOLOR", NULL, NULL, IUPAF_SAMEASSYSTEM, "DLGBGCOLOR", IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "IMAGE", NULL, cocoaMenuItemSetImageAttrib, NULL, NULL, IUPAF_IHANDLENAME|IUPAF_NO_DEFAULTVALUE|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "IMPRESS", NULL, cocoaMenuItemSetImageAttrib, NULL, NULL, IUPAF_IHANDLENAME|IUPAF_NO_DEFAULTVALUE|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TITLEIMAGE", NULL, cocoaMenuItemSetImageAttrib, NULL, NULL, IUPAF_IHANDLENAME|IUPAF_NO_DEFAULTVALUE|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "HIDEMARK", NULL, cocoaMenuItemSetHideMarkAttrib, NULL, NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "AUTOTOGGLE", NULL, NULL, NULL, NULL, IUPAF_NO_INHERIT);
#ifndef GNUSTEP
  iupClassRegisterAttribute(ic, "APPMENU", NULL, cocoaMenuItemSetAppMenuAttrib, NULL, NULL, IUPAF_NO_INHERIT);
#else
  iupClassRegisterAttribute(ic, "APPMENU", NULL, NULL, NULL, NULL, IUPAF_NOT_SUPPORTED|IUPAF_NO_INHERIT);
#endif
}

/*******************************************************************************************/
/* SUBMENU (IupSubmenu)                                                                    */
/*******************************************************************************************/

static int cocoaSubmenuSetTitleAttrib(Ihandle* ih, const char* value)
{
  NSMenuItem* item = (NSMenuItem*)ih->handle;
  if (!item) return 0;

  if (!value) value = "";

  const char* tab_pos = strchr(value, '\t');
  char* title_part;

  if (tab_pos)
  {
      int len = tab_pos - value;
      title_part = (char*)malloc(len + 1);
      iupStrCopyN(title_part, len + 1, value);
  }
  else
  {
      title_part = iupStrDup(value);
  }

  cocoaMenuSetTitle(ih, item, title_part);

  if ([item hasSubmenu])
  {
    NSString* ns_title = [item title];
    if (!ns_title) ns_title = @"";
    [[item submenu] setTitle:ns_title];
  }

  free(title_part);
  return 1;
}

/*******************************************************************************************/
/* Recent Menu Support                                                                     */
/*******************************************************************************************/

static const void* RECENT_MENU_ASSOCIATED_OBJ_KEY = &RECENT_MENU_ASSOCIATED_OBJ_KEY;

@interface IupCocoaRecentMenuItemTarget : NSObject
{
    Ihandle* _menu;
    int _index;
}
@property (nonatomic, assign) Ihandle* menu;
@property (nonatomic, assign) int index;
- (instancetype) initWithMenu:(Ihandle*)menu index:(int)index;
- (void) onRecentItemAction:(id)sender;
@end

@implementation IupCocoaRecentMenuItemTarget
@synthesize menu = _menu;
@synthesize index = _index;

- (instancetype) initWithMenu:(Ihandle*)menu index:(int)index
{
    self = [super init];
    if (self)
    {
        _menu = menu;
        _index = index;
    }
    return self;
}

- (void) dealloc
{
    _menu = NULL;
    [super dealloc];
}

- (void) onRecentItemAction:(id)sender
{
    if (!_menu) return;

    Icallback recent_cb = (Icallback)iupAttribGet(_menu, "_IUP_RECENT_CB");
    Ihandle* config = (Ihandle*)iupAttribGet(_menu, "_IUP_CONFIG");

    if (recent_cb && config)
    {
        char attr_name[32];
        const char* filename;

        snprintf(attr_name, sizeof(attr_name), "_IUP_RECENT_FILE%d", _index);
        filename = iupAttribGet(_menu, attr_name);

        if (filename)
        {
            IupSetStrAttribute(config, "RECENTFILENAME", filename);
            IupSetStrAttribute(config, "TITLE", filename);
            config->parent = _menu;

            if (recent_cb(config) == IUP_CLOSE)
                IupExitLoop();

            config->parent = NULL;
            IupSetAttribute(config, "RECENTFILENAME", NULL);
            IupSetAttribute(config, "TITLE", NULL);
        }
    }
}

@end

IUP_SDK_API int iupdrvRecentMenuInit(Ihandle* menu, int max_recent, Icallback recent_cb)
{
    iupAttribSetInt(menu, "_IUP_RECENT_MAX", max_recent);
    iupAttribSet(menu, "_IUP_RECENT_CB", (char*)recent_cb);
    iupAttribSetInt(menu, "_IUP_RECENT_COUNT", 0);
    return 0;
}

IUP_SDK_API int iupdrvRecentMenuUpdate(Ihandle* menu, const char** filenames, int count, Icallback recent_cb)
{
    NSMenu* nsmenu;
    int max_recent, existing, i;

    if (!menu || !menu->handle)
        return -1;

    nsmenu = (NSMenu*)menu->handle;
    max_recent = iupAttribGetInt(menu, "_IUP_RECENT_MAX");
    existing = iupAttribGetInt(menu, "_IUP_RECENT_COUNT");

    if (count > max_recent)
        count = max_recent;

    iupAttribSet(menu, "_IUP_RECENT_CB", (char*)recent_cb);

    for (i = 0; i < count; i++)
    {
        char attr_name[32];
        NSString* title = iupcocoaStrToNSString(filenames[i]);

        snprintf(attr_name, sizeof(attr_name), "_IUP_RECENT_FILE%d", i);
        iupAttribSetStr(menu, attr_name, filenames[i]);

        if (i < existing)
        {
            NSMenuItem* item = [nsmenu itemAtIndex:i];
            [item setTitle:title];
        }
        else
        {
            IupCocoaRecentMenuItemTarget* target = [[IupCocoaRecentMenuItemTarget alloc] initWithMenu:menu index:i];
            NSMenuItem* item = [[NSMenuItem alloc] initWithTitle:title
                                                          action:@selector(onRecentItemAction:)
                                                   keyEquivalent:@""];
            [item setTarget:target];
            [item setTag:i];
            objc_setAssociatedObject(item, RECENT_MENU_ASSOCIATED_OBJ_KEY, target, OBJC_ASSOCIATION_RETAIN);
            [target release];

            [nsmenu insertItem:item atIndex:i];
            [item release];
        }
    }

    while ([nsmenu numberOfItems] > count && existing > count)
    {
        NSMenuItem* item = [nsmenu itemAtIndex:count];
        [item setTarget:nil];
        objc_setAssociatedObject(item, RECENT_MENU_ASSOCIATED_OBJ_KEY, nil, OBJC_ASSOCIATION_RETAIN);
        [nsmenu removeItemAtIndex:count];
        existing--;

        char attr_name[32];
        snprintf(attr_name, sizeof(attr_name), "_IUP_RECENT_FILE%d", existing);
        iupAttribSet(menu, attr_name, NULL);
    }

    iupAttribSetInt(menu, "_IUP_RECENT_COUNT", count);
    return 0;
}

static int cocoaSubmenuMapMethod(Ihandle* ih)
{
  if (!ih->parent || !ih->parent->handle) return IUP_ERROR;
  NSMenu* parent_menu = (NSMenu*)ih->parent->handle;
  if (![parent_menu isKindOfClass:[NSMenu class]]) return IUP_ERROR;

  NSMenuItem* item = [[NSMenuItem alloc] initWithTitle:@"" action:nil keyEquivalent:@""];
  ih->handle = item;
  ih->serial = iupMenuGetChildId(ih);

  IupCocoaMenuItemTarget* target = [[IupCocoaMenuItemTarget alloc] initWithIhandle:ih];
  [item setTarget:target];
  [item setTag:ih->serial];
  objc_setAssociatedObject(item, MENUITEM_TARGET_ASSOCIATED_OBJ_KEY, target, OBJC_ASSOCIATION_RETAIN);
  objc_setAssociatedObject(item, IHANDLE_ASSOCIATED_OBJ_KEY, (id)ih, OBJC_ASSOCIATION_ASSIGN);
  [target release];

  int pos = IupGetChildPos(ih->parent, ih);
  if (iupMenuIsMenuBar(ih->parent)) pos++;

  [parent_menu insertItem:item atIndex:pos];
  return IUP_NOERROR;
}

static void cocoaSubmenuUnMapMethod(Ihandle* ih)
{
  NSMenuItem* item = (NSMenuItem*)ih->handle;
  if (!item) return;
  [[item menu] removeItem:item];
  [item setTarget:nil];
  [item setSubmenu:nil];
  objc_setAssociatedObject(item, MENUITEM_TARGET_ASSOCIATED_OBJ_KEY, nil, OBJC_ASSOCIATION_RETAIN);
  objc_setAssociatedObject(item, IHANDLE_ASSOCIATED_OBJ_KEY, nil, OBJC_ASSOCIATION_ASSIGN);
  [item release];
  ih->handle = NULL;
}

IUP_SDK_API void iupdrvSubmenuInitClass(Iclass* ic)
{
  ic->Map = cocoaSubmenuMapMethod;
  ic->UnMap = cocoaSubmenuUnMapMethod;
  iupClassRegisterAttribute(ic, "TITLE", NULL, cocoaSubmenuSetTitleAttrib, NULL, NULL, IUPAF_NO_DEFAULTVALUE|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FONT", NULL, cocoaMenuItemSetFontAttrib, IUPAF_SAMEASSYSTEM, "DEFAULTFONT", IUPAF_NOT_MAPPED);
  iupClassRegisterAttribute(ic, "ACTIVE", cocoaMenuItemGetActiveAttrib, cocoaMenuItemSetActiveAttrib, IUPAF_SAMEASSYSTEM, "YES", IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "BGCOLOR", NULL, NULL, IUPAF_SAMEASSYSTEM, "DLGBGCOLOR", IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "IMAGE", NULL, cocoaMenuItemSetImageAttrib, NULL, NULL, IUPAF_IHANDLENAME|IUPAF_NO_DEFAULTVALUE|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TITLEIMAGE", NULL, cocoaMenuItemSetImageAttrib, NULL, NULL, IUPAF_IHANDLENAME|IUPAF_NO_DEFAULTVALUE|IUPAF_NO_INHERIT);
}