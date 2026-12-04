/** \file
 * \brief MAC Driver iupdrvSetGlobal
 *
 * See Copyright Notice in "iup.h"
 */

#include <stdio.h>
#include <string.h>

#ifndef GNUSTEP
#import <ApplicationServices/ApplicationServices.h>
#else
#import <GNUstepGUI/GSTheme.h>
#endif

#include "iup.h"
#include "iupcbs.h"
#include "iupkey.h"
#include "iup_object.h"
#include "iup_str.h"
#include "iup_drv.h"
#include "iup_drvinfo.h"
#include "iup_key.h"
#include "iup_singleinstance.h"

#include "iupcocoa_drv.h"


int utf8autoconvert = 1;
#ifndef GNUSTEP
static CFMachPortRef eventTap = NULL;
static CFRunLoopSourceRef runLoopSource = NULL;
#endif

static NSRect iupCocoaGetVirtualScreenRect(void)
{
  NSArray* screens = [NSScreen screens];
  if ([screens count] == 0)
    return NSZeroRect;

  NSRect virtualRect = [[screens objectAtIndex:0] frame];

  for (NSScreen* screen in screens)
  {
    NSRect screenFrame = [screen frame];
    virtualRect = NSUnionRect(virtualRect, screenFrame);
  }

  return virtualRect;
}

#ifndef GNUSTEP
static void cocoaGlobalBuildStatus(CGEventFlags flags, char* status)
{
  if (flags & kCGEventFlagMaskShift)
    iupKEY_SETSHIFT(status);
  if (flags & kCGEventFlagMaskControl)
    iupKEY_SETCONTROL(status);
  if (flags & kCGEventFlagMaskAlternate)
    iupKEY_SETALT(status);
  if (flags & kCGEventFlagMaskCommand)
    iupKEY_SETSYS(status);

  if (CGEventSourceButtonState(kCGEventSourceStateHIDSystemState, kCGMouseButtonLeft))
    iupKEY_SETBUTTON1(status);
  if (CGEventSourceButtonState(kCGEventSourceStateHIDSystemState, kCGMouseButtonRight))
    iupKEY_SETBUTTON3(status);
  if (CGEventSourceButtonState(kCGEventSourceStateHIDSystemState, kCGMouseButtonCenter))
    iupKEY_SETBUTTON2(status);
}

static int cocoaGlobalMapButton(int64_t button_number)
{
  if (button_number == 0) return IUP_BUTTON1;
  if (button_number == 1) return IUP_BUTTON3;
  if (button_number == 2) return IUP_BUTTON2;
  return IUP_BUTTON1 + (int)button_number;
}

static CGEventRef iupCocoaGlobalEventCallback(CGEventTapProxy proxy, CGEventType type, CGEventRef event, void* refcon)
{
  if (type == kCGEventTapDisabledByTimeout)
  {
    if (eventTap)
      CGEventTapEnable(eventTap, true);
    return event;
  }

  switch (type)
  {
    case kCGEventLeftMouseDown:
    case kCGEventRightMouseDown:
    case kCGEventOtherMouseDown:
    case kCGEventLeftMouseUp:
    case kCGEventRightMouseUp:
    case kCGEventOtherMouseUp:
    {
      IFiiiis cb = (IFiiiis)IupGetFunction("GLOBALBUTTON_CB");
      if (cb)
      {
        int pressed = (type == kCGEventLeftMouseDown || type == kCGEventRightMouseDown || type == kCGEventOtherMouseDown);
        CGPoint location = CGEventGetLocation(event);
        int64_t button_number = CGEventGetIntegerValueField(event, kCGMouseEventButtonNumber);
        char status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;

        cocoaGlobalBuildStatus(CGEventGetFlags(event), status);

        if (pressed)
        {
          int64_t click_count = CGEventGetIntegerValueField(event, kCGMouseEventClickState);
          if (click_count == 2)
            iupKEY_SETDOUBLE(status);
        }

        int iup_y = (int)location.y;
        cb(cocoaGlobalMapButton(button_number), pressed, (int)location.x, iup_y, status);
      }
      break;
    }
    case kCGEventMouseMoved:
    case kCGEventLeftMouseDragged:
    case kCGEventRightMouseDragged:
    case kCGEventOtherMouseDragged:
    {
      IFiis cb = (IFiis)IupGetFunction("GLOBALMOTION_CB");
      if (cb)
      {
        CGPoint location = CGEventGetLocation(event);
        char status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;

        cocoaGlobalBuildStatus(CGEventGetFlags(event), status);

        int iup_y = (int)location.y;
        cb((int)location.x, iup_y, status);
      }
      break;
    }
    case kCGEventScrollWheel:
    {
      IFfiis cb = (IFfiis)IupGetFunction("GLOBALWHEEL_CB");
      if (cb)
      {
        CGPoint location = CGEventGetLocation(event);
        int64_t delta = CGEventGetIntegerValueField(event, kCGScrollWheelEventDeltaAxis1);
        char status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;

        cocoaGlobalBuildStatus(CGEventGetFlags(event), status);

        int iup_y = (int)location.y;
        cb((float)(-delta), (int)location.x, iup_y, status);
      }
      break;
    }
    case kCGEventKeyDown:
    case kCGEventKeyUp:
    {
      IFii cb = (IFii)IupGetFunction("GLOBALKEYPRESS_CB");
      if (cb)
      {
        int pressed = (type == kCGEventKeyDown) ? 1 : 0;
        int code = iupcocoaKeyDecode(event);
        if (code != 0)
          cb(code, pressed);
      }
      break;
    }
    default:
      break;
  }

  (void)proxy;
  (void)refcon;
  return event;
}
#endif /* !GNUSTEP */

#ifdef GNUSTEP
IUP_DRV_API void iupcocoaGnustepSetPrimaryDefault(NSString* key, id value)
{
  NSUserDefaults* defaults = [NSUserDefaults standardUserDefaults];
  NSMutableDictionary* domain = [[defaults volatileDomainForName:@"GSPrimaryDomain"] mutableCopy];
  if (!domain)
    domain = [[NSMutableDictionary alloc] init];
  if (value)
    [domain setObject:value forKey:key];
  else
    [domain removeObjectForKey:key];
  [defaults removeVolatileDomainForName:@"GSPrimaryDomain"];
  [defaults setVolatileDomain:domain forName:@"GSPrimaryDomain"];
  [domain release];
}

IUP_DRV_API int iupcocoaGnustepSetTheme(const char* name)
{
  if (name && name[0])
  {
    NSString* theme_name = iupcocoaStrToNSString(name);
    GSTheme* theme = [GSTheme loadThemeNamed:theme_name];
    if (!theme)
      return 0;
    iupcocoaGnustepSetPrimaryDefault(@"GSTheme", theme_name);
    [GSTheme setTheme:theme];
  }
  else
  {
    iupcocoaGnustepSetPrimaryDefault(@"GSTheme", nil);
    NSString* user_theme = [[NSUserDefaults standardUserDefaults] stringForKey:@"GSTheme"];
    [GSTheme setTheme:[user_theme length] ? [GSTheme loadThemeNamed:user_theme] : nil];
  }
  return 1;
}
#endif

static int cocoaSetGlobal(const char* name, const char* value)
{
  if (iupStrEqual(name, "SINGLEINSTANCE"))
  {
    if (iupdrvSingleInstanceSet(value))
      return 0;
    else
      return 1;
  }
  if (iupStrEqual(name, "INPUTCALLBACKS"))
  {
#ifndef GNUSTEP
    if (iupStrBoolean(value))
    {
      if (!eventTap)
      {
        CGEventMask mask = (1 << kCGEventMouseMoved)    | (1 << kCGEventLeftMouseDragged) |
                           (1 << kCGEventRightMouseDragged) | (1 << kCGEventOtherMouseDragged) |
                           (1 << kCGEventLeftMouseDown) | (1 << kCGEventLeftMouseUp) |
                           (1 << kCGEventRightMouseDown)  | (1 << kCGEventRightMouseUp) |
                           (1 << kCGEventOtherMouseDown)| (1 << kCGEventOtherMouseUp) |
                           (1 << kCGEventScrollWheel) |
                           (1 << kCGEventKeyDown) | (1 << kCGEventKeyUp);

        eventTap = CGEventTapCreate(kCGAnnotatedSessionEventTap, kCGHeadInsertEventTap,
                                             kCGEventTapOptionListenOnly, mask,
                                             iupCocoaGlobalEventCallback, NULL);
        if (!eventTap)
        {
          NSLog(@"IUP: CGEventTapCreate failed; check Privacy & Security > Input Monitoring");
          return 0;
        }

        runLoopSource = CFMachPortCreateRunLoopSource(kCFAllocatorDefault, eventTap, 0);
        if (!runLoopSource)
        {
          CFRelease(eventTap);
          eventTap = NULL;
          return 0;
        }
        CFRunLoopAddSource(CFRunLoopGetCurrent(), runLoopSource, kCFRunLoopCommonModes);
        CGEventTapEnable(eventTap, true);
      }
    }
    else
    {
      if (eventTap)
      {
        CGEventTapEnable(eventTap, false);

        if (runLoopSource)
        {
          CFRunLoopRemoveSource(CFRunLoopGetCurrent(), runLoopSource, kCFRunLoopCommonModes);
          CFRelease(runLoopSource);
          runLoopSource = NULL;
        }

        CFRelease(eventTap);
        eventTap = NULL;
      }
    }
    return 1;
#else
    (void)value;
    return 0;
#endif
  }
  if (iupStrEqual(name, "UTF8MODE"))
  {
    if (!value || iupStrBoolean(value))
      utf8autoconvert = 0;
    else
      utf8autoconvert = 1;
    return 1;
  }
  if (iupStrEqual(name, "UTF8AUTOCONVERT"))
  {
    if (!value || iupStrBoolean(value))
      utf8autoconvert = 1;
    else
      utf8autoconvert = 0;
    return 0;
  }
  if (iupStrEqual(name, "MENU"))
  {
    Ihandle* ih = (Ihandle*)value;
    if (ih && iupObjectCheck(ih))
    {
      if (!ih->handle)
        IupMap(ih);

      iupcocoaMenuSetApplicationMenu(ih);
    }
    else
    {
      iupcocoaMenuSetApplicationMenu(NULL);
    }
    return 1;
  }
#ifdef GNUSTEP
  if (iupStrEqual(name, "GNUSTEPTHEME"))
  {
    if (!iupcocoaGnustepSetTheme(value))
      return 0;
    iupcocoaSetGlobalColors();
    return 1;
  }
#endif
  if (iupStrEqual(name, "ACTIVATIONPOLICY"))
  {
    NSApplicationActivationPolicy old_policy = [[NSApplication sharedApplication] activationPolicy];
    NSApplicationActivationPolicy new_policy;

    if (iupStrEqual(value, "REGULAR"))
      new_policy = NSApplicationActivationPolicyRegular;
    else if (iupStrEqual(value, "ACCESSORY"))
      new_policy = NSApplicationActivationPolicyAccessory;
    else if (iupStrEqual(value, "PROHIBITED"))
      new_policy = NSApplicationActivationPolicyProhibited;
    else
      return 0;

    if (old_policy != new_policy)
    {
      if ([[NSApplication sharedApplication] setActivationPolicy:new_policy])
      {
        if (new_policy == NSApplicationActivationPolicyRegular ||
            new_policy == NSApplicationActivationPolicyAccessory)
        {
          [[NSApplication sharedApplication] activateIgnoringOtherApps:YES];
        }
      }
    }
    return 1;
  }

  return 1;
}

IUP_SDK_API int iupdrvSetGlobal(const char* name, const char* value)
{
  @autoreleasepool {
    return cocoaSetGlobal(name, value);
  }
}

static char * cocoaGetGlobal(const char* name)
{
  if (iupStrEqual(name, "VIRTUALSCREEN"))
  {
    NSRect primary_screen_rect = [[NSScreen mainScreen] frame];
    CGFloat primary_screen_top = primary_screen_rect.origin.y + primary_screen_rect.size.height;

    NSRect rect = iupCocoaGetVirtualScreenRect();
    CGFloat virtual_top = rect.origin.y + rect.size.height;

    int iup_x = (int)rect.origin.x;
    int iup_y = (int)(primary_screen_top - virtual_top);

    return iupStrReturnStrf("%d %d %d %d", iup_x, iup_y, (int)rect.size.width, (int)rect.size.height);
  }
  if (iupStrEqual(name, "MONITORSCOUNT"))
  {
    return iupStrReturnInt([[NSScreen screens] count]);
  }
  if (iupStrEqual(name, "MONITORSINFO"))
  {
    NSArray* arr = [NSScreen screens];
    NSUInteger monitors_count = [arr count];
    char* str = iupStrGetMemory(monitors_count * 50);
    char* pstr = str;

    NSRect primary_screen_rect = [[NSScreen mainScreen] frame];
    CGFloat primary_screen_top = primary_screen_rect.origin.y + primary_screen_rect.size.height;

    for (NSScreen* screen in arr)
    {
      NSRect frame = [screen frame];
      CGFloat screen_top = frame.origin.y + frame.size.height;
      int iup_x = (int)frame.origin.x;
      int iup_y = (int)(primary_screen_top - screen_top);
      pstr += snprintf(pstr, (monitors_count * 50) - (pstr - str), "%d %d %d %d\n", iup_x, iup_y, (int)frame.size.width, (int)frame.size.height);
    }
    return str;
  }
  if (iupStrEqual(name, "TRUECOLORCANVAS"))
  {
    return iupStrReturnBoolean(iupdrvGetScreenDepth() > 8);
  }
  if (iupStrEqual(name, "UTF8MODE"))
  {
    return iupStrReturnBoolean(!utf8autoconvert);
  }
  if (iupStrEqual(name, "UTF8AUTOCONVERT"))
  {
    return iupStrReturnBoolean(utf8autoconvert);
  }
  if (iupStrEqual(name, "MENU"))
  {
    return (char*)iupcocoaMenuGetApplicationMenu();
  }
  if (iupStrEqual(name, "ACTIVATIONPOLICY"))
  {
    NSApplicationActivationPolicy activation_policy = [[NSApplication sharedApplication] activationPolicy];
    switch (activation_policy)
    {
      case NSApplicationActivationPolicyRegular:
        return "REGULAR";
      case NSApplicationActivationPolicyAccessory:
        return "ACCESSORY";
      case NSApplicationActivationPolicyProhibited:
        return "PROHIBITED";
      default:
        return NULL;
    }
  }
#ifdef GNUSTEP
  if (iupStrEqual(name, "GNUSTEPTHEME"))
  {
    GSTheme* theme = [GSTheme theme];
    if (theme)
    {
      NSString* theme_name = [theme name];
      if (theme_name)
        return iupStrReturnStr([theme_name UTF8String]);
    }
    return NULL;
  }
#endif

  return NULL;
}

IUP_SDK_API char* iupdrvGetGlobal(const char* name)
{
  @autoreleasepool {
    return cocoaGetGlobal(name);
  }
}

#ifndef GNUSTEP
#include <dlfcn.h>

#define IUPCOCOA_HOTKEY_MAX 64

typedef void* IupCarbonRef;
typedef struct { UInt32 eventClass; UInt32 eventKind; } IupCarbonEventTypeSpec;
typedef struct { UInt32 signature; UInt32 id; } IupCarbonHotKeyID;
typedef OSStatus (*IupCarbonHandlerProc)(IupCarbonRef call, IupCarbonRef event, void* data);

enum
{
  kEventClassKeyboard = 0x6B657962,
  kEventHotKeyPressed = 5,
  kEventParamDirectObject = 0x2D2D2D2D,
  typeEventHotKeyID = 0x686B6964,
  cmdKey = 1 << 8,
  shiftKey = 1 << 9,
  optionKey = 1 << 11,
  controlKey = 1 << 12
};

#define IUPCOCOA_HOTKEY_SIGNATURE 0x49555048

static void* cocoa_carbon = NULL;
static OSStatus (*cocoa_RegisterEventHotKey)(UInt32, UInt32, IupCarbonHotKeyID, IupCarbonRef, UInt32, IupCarbonRef*) = NULL;
static OSStatus (*cocoa_UnregisterEventHotKey)(IupCarbonRef) = NULL;
static IupCarbonRef (*cocoa_GetApplicationEventTarget)(void) = NULL;
static OSStatus (*cocoa_InstallEventHandler)(IupCarbonRef, IupCarbonHandlerProc, unsigned long, const IupCarbonEventTypeSpec*, void*, IupCarbonRef*) = NULL;
static OSStatus (*cocoa_RemoveEventHandler)(IupCarbonRef) = NULL;
static OSStatus (*cocoa_GetEventParameter)(IupCarbonRef, UInt32, UInt32, UInt32*, unsigned long, unsigned long*, void*) = NULL;

static IupCarbonRef cocoa_hotkey_refs[IUPCOCOA_HOTKEY_MAX];
static int cocoa_hotkey_codes[IUPCOCOA_HOTKEY_MAX];
static int cocoa_hotkey_count = 0;
static IupCarbonRef cocoa_hotkey_handler = NULL;

static int cocoaHotKeyOpen(void)
{
  if (cocoa_carbon)
    return 1;

  cocoa_carbon = dlopen("/System/Library/Frameworks/Carbon.framework/Carbon", RTLD_LAZY | RTLD_LOCAL);
  if (!cocoa_carbon)
    return 0;

  cocoa_RegisterEventHotKey = (OSStatus (*)(UInt32, UInt32, IupCarbonHotKeyID, IupCarbonRef, UInt32, IupCarbonRef*))dlsym(cocoa_carbon, "RegisterEventHotKey");
  cocoa_UnregisterEventHotKey = (OSStatus (*)(IupCarbonRef))dlsym(cocoa_carbon, "UnregisterEventHotKey");
  cocoa_GetApplicationEventTarget = (IupCarbonRef (*)(void))dlsym(cocoa_carbon, "GetApplicationEventTarget");
  cocoa_InstallEventHandler = (OSStatus (*)(IupCarbonRef, IupCarbonHandlerProc, unsigned long, const IupCarbonEventTypeSpec*, void*, IupCarbonRef*))dlsym(cocoa_carbon, "InstallEventHandler");
  cocoa_RemoveEventHandler = (OSStatus (*)(IupCarbonRef))dlsym(cocoa_carbon, "RemoveEventHandler");
  cocoa_GetEventParameter = (OSStatus (*)(IupCarbonRef, UInt32, UInt32, UInt32*, unsigned long, unsigned long*, void*))dlsym(cocoa_carbon, "GetEventParameter");

  if (!cocoa_RegisterEventHotKey || !cocoa_UnregisterEventHotKey || !cocoa_GetApplicationEventTarget ||
      !cocoa_InstallEventHandler || !cocoa_RemoveEventHandler || !cocoa_GetEventParameter)
  {
    dlclose(cocoa_carbon);
    cocoa_carbon = NULL;
    return 0;
  }
  return 1;
}

static OSStatus cocoaHotKeyHandler(IupCarbonRef call, IupCarbonRef event, void* data)
{
  IupCarbonHotKeyID hotkey_id;
  (void)call;
  (void)data;

  if (cocoa_GetEventParameter(event, kEventParamDirectObject, typeEventHotKeyID, NULL, sizeof(hotkey_id), NULL, &hotkey_id) == noErr &&
      hotkey_id.id >= 1 && (int)hotkey_id.id <= cocoa_hotkey_count)
    iupHotKeyCall(cocoa_hotkey_codes[hotkey_id.id - 1]);
  return noErr;
}
#endif

static int cocoaHotKeyRegister(int key)
{
#ifndef GNUSTEP
  IupCarbonHotKeyID hotkey_id;
  UInt32 mods = 0;
  int mac_code = iupcocoaKeyMacCode(iup_XkeyBase(key));

  if (mac_code < 0 || cocoa_hotkey_count >= IUPCOCOA_HOTKEY_MAX || !cocoaHotKeyOpen())
    return 0;

  if (!cocoa_hotkey_handler)
  {
    IupCarbonEventTypeSpec spec = { kEventClassKeyboard, kEventHotKeyPressed };
    if (cocoa_InstallEventHandler(cocoa_GetApplicationEventTarget(), cocoaHotKeyHandler, 1, &spec, NULL, &cocoa_hotkey_handler) != noErr)
      return 0;
  }

  if (iup_isSysXkey(key)) mods |= cmdKey;
  if (iup_isShiftXkey(key)) mods |= shiftKey;
  if (iup_isAltXkey(key)) mods |= optionKey;
  if (iup_isCtrlXkey(key)) mods |= controlKey;

  hotkey_id.signature = IUPCOCOA_HOTKEY_SIGNATURE;
  hotkey_id.id = (UInt32)(cocoa_hotkey_count + 1);
  if (cocoa_RegisterEventHotKey((UInt32)mac_code, mods, hotkey_id, cocoa_GetApplicationEventTarget(), 0, &cocoa_hotkey_refs[cocoa_hotkey_count]) != noErr)
    return 0;

  cocoa_hotkey_codes[cocoa_hotkey_count] = key;
  cocoa_hotkey_count++;
  return 1;
#else
  (void)key;
  return 0;
#endif
}

static void cocoaHotKeyUnregisterAll(void)
{
#ifndef GNUSTEP
  int i;
  for (i = 0; i < cocoa_hotkey_count; i++)
    cocoa_UnregisterEventHotKey(cocoa_hotkey_refs[i]);
  cocoa_hotkey_count = 0;

  if (cocoa_hotkey_handler)
  {
    cocoa_RemoveEventHandler(cocoa_hotkey_handler);
    cocoa_hotkey_handler = NULL;
  }
#endif
}

IUP_SDK_API void iupdrvHotKeySet(const int* keys, const char** descs, int count, int* granted)
{
  int i;
  (void)descs;
  cocoaHotKeyUnregisterAll();
  for (i = 0; i < count; i++)
    granted[i] = cocoaHotKeyRegister(keys[i]);
}
