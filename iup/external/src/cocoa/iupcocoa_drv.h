/** \file
 * \brief macOS Cocoa Driver
 *
 * See Copyright Notice in "iup.h"
 */

#ifndef __IUPMAC_DRV_H
#define __IUPMAC_DRV_H

#ifdef __cplusplus
extern "C" {
#endif

#ifndef GNUSTEP
#include <os/log.h>
#endif

#import <Foundation/Foundation.h>
#import <AppKit/AppKit.h>
#import <objc/runtime.h>

#ifdef GNUSTEP
#include "iupcocoa_gnustep.h"
#endif

/* GNUstep's theme draws its native push button bevel only for the default style */
#ifdef GNUSTEP
#define IUPCOCOA_PUSH_BEZEL ((NSBezelStyle)0)
#else
#define IUPCOCOA_PUSH_BEZEL NSBezelStyleRegularSquare
#endif

#include "iup_export.h"
#include "iup_image.h"


IUP_DRV_API extern const void* IHANDLE_ASSOCIATED_OBJ_KEY;
IUP_DRV_API extern const void* MAINVIEW_ASSOCIATED_OBJ_KEY;
IUP_DRV_API extern const void* ROOTVIEW_ASSOCIATED_OBJ_KEY;

#ifndef GNUSTEP
#define iupcocoaLog(...) os_log(OS_LOG_DEFAULT, __VA_ARGS__)
#define iupcocoaLogDebug(...) os_log_debug(OS_LOG_DEFAULT, __VA_ARGS__)
#define iupcocoaLogInfo(...) os_log_info(OS_LOG_DEFAULT, __VA_ARGS__)
#define iupcocoaLogNotice(...) os_log(OS_LOG_DEFAULT, __VA_ARGS__)
#define iupcocoaLogWarning(...) os_log_error(OS_LOG_DEFAULT, __VA_ARGS__)
#define iupcocoaLogError(...) os_log_error(OS_LOG_DEFAULT, __VA_ARGS__)
#define iupcocoaLogCritical(...) os_log_fault(OS_LOG_DEFAULT, __VA_ARGS__)
#define iupcocoaNSLog(FORMAT, ...) os_log_info(OS_LOG_DEFAULT, "%{public}@", [NSString stringWithFormat:FORMAT, ##__VA_ARGS__])
#endif /* !GNUSTEP */

IUP_DRV_API NSView* iupcocoaGetRootView(Ihandle* ih);
IUP_DRV_API NSView* iupcocoaGetMainView(Ihandle* ih);
IUP_DRV_API CGColorSpaceRef iupcocoaGetRGBColorSpace(void);
IUP_DRV_API NSBitmapImageRep* iupcocoaRetagBitmapRepSRGB(NSBitmapImageRep* rep);
IUP_DRV_API NSControlSize iupcocoaGetControlSize(Ihandle* ih);
IUP_DRV_API NSFont* iupcocoaGetControlSizeFont(NSControlSize size);
IUP_DRV_API void iupcocoaSetViewControlSize(NSView* view, NSControlSize size);
IUP_DRV_API void iupcocoaSetAssociatedViews(Ihandle* ih, NSView* main_view, NSView* root_view);

IUP_DRV_API void iupcocoaAddToParent(Ihandle* ih);
IUP_DRV_API void iupcocoaRemoveFromParent(Ihandle* ih);

IUP_DRV_API NSView* iupcocoaCommonBaseLayoutGetParentView(Ihandle* ih);
IUP_DRV_API NSView* iupcocoaCommonBaseLayoutGetChildView(Ihandle* ih);
IUP_DRV_API void iupcocoaSetViewFrame(NSView* view, NSRect rect);

/* Invalid UTF-8 sequences become U+FFFD; NULL returns nil. */
IUP_DRV_API NSString* iupcocoaStrToNSString(const char* str);
IUP_DRV_API NSUInteger iupcocoaStrAdvanceChars(NSString* text, NSUInteger from, NSUInteger count);
IUP_DRV_API NSUInteger iupcocoaStrCountChars(NSString* text, NSUInteger from, NSUInteger to);
IUP_DRV_API NSUInteger iupcocoaStrCharToUnit(NSString* text, int pos);
IUP_DRV_API int iupcocoaStrUnitToChar(NSString* text, NSUInteger unit);

/* Coordinate conversion helpers: Cocoa uses Cartesian (y-up), IUP uses (y-down). */
IUP_DRV_API int iupcocoaComputeCartesianScreenHeightFromIup(int iup_height);
IUP_DRV_API int iupcocoaComputeIupScreenHeightFromCartesian(int cartesian_height);

IUP_DRV_API void iupcocoaLoopWakeStep(void);

IUP_DRV_API void iupcocoaUpdateTip(Ihandle* ih);
IUP_DRV_API void iupcocoaTipsDestroy(Ihandle* ih);

IUP_DRV_API int iupcocoaMenuIsApplicationBar(Ihandle* ih);
IUP_DRV_API void iupcocoaMenuSetApplicationMenu(Ihandle* ih);
IUP_DRV_API Ihandle* iupcocoaMenuGetApplicationMenu(void);
IUP_DRV_API void iupcocoaMenuCleanupApplicationMenu(void);
IUP_DRV_API void iupcocoaEnsureDefaultApplicationMenu(void);

IUP_DRV_API int iupcocoaCommonBaseIupButtonForCocoaButton(NSInteger which_cocoa_button);
IUP_DRV_API bool iupcocoaCommonBaseHandleMouseButtonCallback(Ihandle* ih, NSEvent* the_event, NSView* represented_view, bool is_pressed);
IUP_DRV_API BOOL iupcocoaCommonBaseHandleControlMouseButton(Ihandle* ih, NSEvent* the_event, NSView* represented_view, bool is_pressed);
IUP_DRV_API bool iupcocoaCommonBaseHandleMouseMotionCallback(Ihandle* ih, NSEvent* the_event, NSView* represented_view);
IUP_DRV_API void iupcocoaCommonBaseUpdateMotionArea(NSView* view);
IUP_DRV_API void iupcocoaCanvasDrawBuffer(NSBitmapImageRep* buffer, NSRect bounds);

/* WHEEL_CB: WARNING: IUP does not support delta-y axis. */
IUP_DRV_API bool iupcocoaCommonBaseScrollWheelCallback(Ihandle* ih, NSEvent* the_event, NSView* represented_view, const char* name, CGFloat delta);

IUP_DRV_API void iupcocoaCommonBaseSetContextMenuForWidget(Ihandle* ih, id ih_widget_to_attach_menu_to, Ihandle* menu_ih);
IUP_DRV_API char* iupcocoaCommonBaseGetContextMenuAttrib(Ihandle* ih);
IUP_DRV_API void iupcocoaCommonBaseDestroyContextMenu(Ihandle* ih);

#define IUPCOCOA_NOKEYCODE 0xFFFFu
IUP_DRV_API int iupcocoaKeyMacCode(int iup_code);
IUP_DRV_API bool iupcocoaKeyEvent(Ihandle* ih, NSEvent* ns_event, int mac_key_code, bool is_pressed);
IUP_DRV_API bool iupcocoaKeyEventConsumed(NSEvent* ns_event);
IUP_DRV_API int iupcocoaKeyDecodeEvent(NSEvent* ns_event, int mac_key_code);
IUP_DRV_API bool iupcocoaModifierEvent(Ihandle* ih, NSEvent* ns_event, int mac_key_code);
#ifndef GNUSTEP
IUP_DRV_API int iupcocoaKeyDecode(CGEventRef event);
#endif
IUP_DRV_API void iupcocoaButtonKeySetStatus(NSEvent* ns_event, char* out_status);

/* reload after rows were removed; GNUstep leaves their views behind */
IUP_DRV_API void iupcocoaReloadTableView(NSTableView* tableView);

#ifdef GNUSTEP
/* sets a default in the volatile GSPrimaryDomain, which overrides every other domain and is never saved; nil removes it */
IUP_DRV_API void iupcocoaGnustepSetPrimaryDefault(NSString* key, id value);
/* NULL or empty restores the theme from the user defaults; returns 0 when the theme does not load */
IUP_DRV_API int iupcocoaGnustepSetTheme(const char* name);
/* GNUstep needs drawsGrid=NO and autoresizesAllColumnsToFit=YES set directly; the setters are no-ops */
IUP_DRV_API void iupcocoaGnustepConfigureTableView(NSTableView* tableView);
/* intrinsic content height with fallbacks; -intrinsicContentSize is (-1,-1) on GNUstep */
IUP_DRV_API int iupcocoaGnustepIntrinsicHeight(NSControl* control, int minimum);
/* fill a cellView background under GNUstep, where the transparent textField stamps over prior pixels */
IUP_DRV_API void iupcocoaGnustepFillCellRect(NSView* cellView, NSRect dirtyRect, NSColor* customBackgroundColor);
/* Clamp negative width/height to zero (Opal/cairo locks on zero-determinant CTMs). */
static inline NSRect iupcocoaClampRect(NSRect r)
{
  if (r.size.width  < 0) r.size.width  = 0;
  if (r.size.height < 0) r.size.height = 0;
  return r;
}
#endif

@interface IupCocoaFont : NSObject

@property(nonatomic, retain) NSFont* nativeFont;
@property(nonatomic, retain) NSString* iupFontName;
@property(nonatomic, retain) NSString* typeFace;
@property(nonatomic, retain) NSMutableDictionary* attributeDictionary;
@property(nonatomic, assign) BOOL usesAttributes;
@property(nonatomic, assign) int fontSize;
@property(nonatomic, assign) int charWidth;
@property(nonatomic, assign) int charHeight;
@property(nonatomic, assign) int maxWidth;
@property(nonatomic, assign) int ascent;
@property(nonatomic, assign) int descent;

@end

IUP_DRV_API IupCocoaFont* iupcocoaGetFont(Ihandle* ih);
IUP_DRV_API IupCocoaFont* iupcocoaFindFont(const char* iup_font_name);

IUP_DRV_API int iupcocoaTextFieldCellInset(void);

IUP_DRV_API void iupcocoaTextFieldSaveRange(NSNotification* notification);
IUP_DRV_API id iupcocoaTextFieldEditor(NSWindow* window, id client);
IUP_DRV_API void iupcocoaTextFieldReplace(Ihandle* ih, NSTextField* text_field, NSRange range, NSString* ns_string);
IUP_DRV_API char* iupcocoaTextFieldGetCaret(NSTextField* text_field, int base);
IUP_DRV_API int iupcocoaTextFieldCaretChar(NSTextField* text_field);
IUP_DRV_API void iupcocoaTextFieldSetCaret(NSTextField* text_field, const char* value, int base);
IUP_DRV_API char* iupcocoaTextFieldGetSelection(NSTextField* text_field, int base);
IUP_DRV_API void iupcocoaTextFieldSetSelection(NSTextField* text_field, const char* value, int base);
IUP_DRV_API char* iupcocoaTextFieldGetSelectedText(NSTextField* text_field);
IUP_DRV_API void iupcocoaTextFieldSetSelectedText(Ihandle* ih, NSTextField* text_field, const char* value);
IUP_DRV_API void iupcocoaTextFieldInsert(Ihandle* ih, NSTextField* text_field, const char* value);
IUP_DRV_API void iupcocoaTextFieldScrollTo(NSTextField* text_field, const char* value, int base);

IUP_DRV_API NSMutableAttributedString* iupcocoaBuildMarkupAttributedString(Ihandle* ih, const char* value);

IUP_DRV_API int iupcocoaImageCalculateBytesPerRow(int width, int bytes_per_pixel);

IUP_DRV_API bool iupcocoaDialogExitModal(Ihandle* ih);

IUP_DRV_API NSWindow* iupcocoaDialogGetWindow(Ihandle* ih);

IUP_DRV_API void iupcocoaSetCanFocus(Ihandle* ih, int can);
IUP_DRV_API int iupcocoaAcceptsFirstResponder(Ihandle* ih, int super_accepts);
IUP_DRV_API void iupcocoaFocusIn(Ihandle* ih);
IUP_DRV_API void iupcocoaFocusOut(Ihandle* ih);

IUP_DRV_API void iupcocoaSetGlobalColors(void);

IUP_DRV_API int iupcocoaTrayGetLastButton(void);
IUP_DRV_API int iupcocoaTrayGetLastDclick(void);

#ifdef __cplusplus
}
#endif

#endif
