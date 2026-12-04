/** \file
 * \brief Clipboard for the Cocoa Driver.
 *
 * See Copyright Notice in "iup.h"
 */

#include <string.h>

#include "iup.h"
#include "iupcbs.h"
#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_image.h"
#include "iup_drv.h"

#include "iupcocoa_drv.h"


static int cocoaClipboardSetTextAttrib(Ihandle* ih, const char* value)
{
  (void)ih;
  NSPasteboard* paste_board = [NSPasteboard generalPasteboard];

  if (!value)
  {
    [paste_board clearContents];
    return 0;
  }

  NSString* ns_string = iupcocoaStrToNSString(value);
  if (!ns_string)
  {
    ns_string = @"";
  }

  [paste_board clearContents];
  [paste_board writeObjects:@[ns_string]];

  return 0;
}

static char* cocoaClipboardGetTextAttrib(Ihandle* ih)
{
  (void)ih;
  NSPasteboard* paste_board = [NSPasteboard generalPasteboard];
  NSString* type_available = [paste_board availableTypeFromArray:@[NSPasteboardTypeString]];

  if (type_available)
  {
    NSString* pasteboard_string = [paste_board stringForType:NSPasteboardTypeString];
    return iupStrReturnStr([pasteboard_string UTF8String]);
  }

  return NULL;
}

static char* cocoaClipboardGetTextAvailableAttrib(Ihandle* ih)
{
  (void)ih;
  NSPasteboard* paste_board = [NSPasteboard generalPasteboard];
  NSString* type_available = [paste_board availableTypeFromArray:@[NSPasteboardTypeString]];
  return iupStrReturnBoolean(type_available != nil);
}

static int cocoaClipboardSetImageAttrib(Ihandle* ih, const char* value)
{
  NSPasteboard* paste_board = [NSPasteboard generalPasteboard];

  if (!value)
  {
    [paste_board clearContents];
    return 0;
  }

  NSImage* ns_image = (NSImage*)iupImageGetImage(value, ih, 0, NULL);
  if (ns_image)
  {
    /* NSImage is not an NSPasteboardWriting on GNUstep, so writeObjects: would drop it */
    NSData* tiff_data = [ns_image TIFFRepresentation];
    if (tiff_data)
    {
      [paste_board clearContents];
      [paste_board declareTypes:@[NSPasteboardTypeTIFF] owner:nil];
      [paste_board setData:tiff_data forType:NSPasteboardTypeTIFF];
    }
  }

  return 0;
}

static int cocoaClipboardSetNativeImageAttrib(Ihandle* ih, const char* value)
{
  (void)ih;
  NSPasteboard* paste_board = [NSPasteboard generalPasteboard];
  [paste_board clearContents];

  if (value)
  {
    NSImage* ns_image = (NSImage*)value;
    NSData* tiff_data = [ns_image TIFFRepresentation];
    if (tiff_data)
    {
      [paste_board declareTypes:@[NSPasteboardTypeTIFF] owner:nil];
      [paste_board setData:tiff_data forType:NSPasteboardTypeTIFF];
    }
  }

  return 0;
}

static char* cocoaClipboardGetNativeImageAttrib(Ihandle* ih)
{
  (void)ih;
  NSPasteboard* paste_board = [NSPasteboard generalPasteboard];
  NSData* tiff_data = [paste_board dataForType:NSPasteboardTypeTIFF];

  if (tiff_data)
  {
    NSImage* ns_image = [[NSImage alloc] initWithData:tiff_data];
    if (ns_image)
      return (char*)ns_image;
  }

  return NULL;
}

static char* cocoaClipboardGetImageAvailableAttrib(Ihandle* ih)
{
  (void)ih;
  NSPasteboard* paste_board = [NSPasteboard generalPasteboard];
  return iupStrReturnBoolean([NSImage canInitWithPasteboard:paste_board]);
}

static int cocoaClipboardSetNativeVectorImageAttrib(Ihandle* ih, const char* value)
{
  NSPasteboard* paste_board = [NSPasteboard generalPasteboard];

  if (!value)
  {
    [paste_board clearContents];
    return 0;
  }

  int data_size = iupAttribGetInt(ih, "FORMATDATASIZE");
  if (data_size > 0)
  {
    [paste_board clearContents];
    NSData* pdf_data = [NSData dataWithBytes:value length:data_size];
    [paste_board setData:pdf_data forType:NSPasteboardTypePDF];
  }

  return 0;
}

static char* cocoaClipboardGetNativeVectorImageAttrib(Ihandle* ih)
{
  NSPasteboard* paste_board = [NSPasteboard generalPasteboard];
  NSData* pdf_data = [paste_board dataForType:NSPasteboardTypePDF];

  if (!pdf_data)
  {
    iupAttribSetInt(ih, "FORMATDATASIZE", 0);
    return NULL;
  }

  NSUInteger data_size = [pdf_data length];
  if (data_size == 0)
  {
    iupAttribSetInt(ih, "FORMATDATASIZE", 0);
    return NULL;
  }

  void* data_buffer = iupStrGetMemory((int)data_size);
  memcpy(data_buffer, [pdf_data bytes], data_size);

  iupAttribSetInt(ih, "FORMATDATASIZE", (int)data_size);
  return (char*)data_buffer;
}

static char* cocoaClipboardGetPDFAvailableAttrib(Ihandle* ih)
{
  (void)ih;
  NSPasteboard* paste_board = [NSPasteboard generalPasteboard];
  NSString* type_available = [paste_board availableTypeFromArray:@[NSPasteboardTypePDF]];
  return iupStrReturnBoolean(type_available != nil);
}

static int cocoaClipboardSetSaveNativeVectorImageAttrib(Ihandle* ih, const char* value)
{
  (void)ih;
  if (!value)
  {
    return 0;
  }

  NSPasteboard* paste_board = [NSPasteboard generalPasteboard];
  NSData* pdf_data = [paste_board dataForType:NSPasteboardTypePDF];

  if (pdf_data)
  {
    NSString* path = iupcocoaStrToNSString(value);
    [pdf_data writeToFile:path atomically:NO];
  }

  return 0;
}

static int cocoaClipboardSetAddFormatAttrib(Ihandle* ih, const char* value)
{
  (void)ih;

  if (!value)
    return 0;

  /* Custom pasteboard types on macOS don't require explicit registration. */

  return 0;
}

static int cocoaClipboardSetFormatDataAttrib(Ihandle* ih, const char* value)
{
  NSPasteboard* paste_board = [NSPasteboard generalPasteboard];

  if (!value)
  {
    [paste_board clearContents];
    return 0;
  }

  char* format = iupAttribGetStr(ih, "FORMAT");
  if (!format)
  {
    return 0;
  }

  int data_size = iupAttribGetInt(ih, "FORMATDATASIZE");
  if (data_size <= 0)
  {
    return 0;
  }

  NSString* format_string = iupcocoaStrToNSString(format);
  if (!format_string)
  {
    return 0;
  }

  NSData* ns_data = [[NSData alloc] initWithBytes:value length:data_size];
  [paste_board clearContents];
  [paste_board setData:ns_data forType:format_string];
  [ns_data release];

  return 0;
}

static char* cocoaClipboardGetFormatDataAttrib(Ihandle* ih)
{
  char* format = iupAttribGetStr(ih, "FORMAT");
  if (!format)
  {
    return NULL;
  }

  NSString* format_string = iupcocoaStrToNSString(format);
  if (!format_string)
  {
    return NULL;
  }

  NSPasteboard* paste_board = [NSPasteboard generalPasteboard];
  NSData* ns_data = [paste_board dataForType:format_string];

  if (!ns_data)
  {
    iupAttribSetInt(ih, "FORMATDATASIZE", 0);
    return NULL;
  }

  NSUInteger data_size = [ns_data length];
  if (data_size == 0)
  {
    iupAttribSetInt(ih, "FORMATDATASIZE", 0);
    return NULL;
  }

  void* data_buffer = iupStrGetMemory((int)data_size + 1);
  memcpy(data_buffer, [ns_data bytes], data_size);

  iupAttribSetInt(ih, "FORMATDATASIZE", (int)data_size);
  return (char*)data_buffer;
}

static char* cocoaClipboardGetFormatAvailableAttrib(Ihandle* ih)
{
  char* format = iupAttribGetStr(ih, "FORMAT");
  if (!format)
  {
    return iupStrReturnBoolean(0);
  }

  NSString* format_string = iupcocoaStrToNSString(format);
  if (!format_string)
  {
    return iupStrReturnBoolean(0);
  }

  NSPasteboard* paste_board = [NSPasteboard generalPasteboard];
  NSString* type_available = [paste_board availableTypeFromArray:@[format_string]];
  return iupStrReturnBoolean(type_available != nil);
}

static int cocoaClipboardSetFormatDataStringAttrib(Ihandle* ih, const char* value)
{
  if (value)
    iupAttribSetInt(ih, "FORMATDATASIZE", (int)strlen(value) + 1);

  return cocoaClipboardSetFormatDataAttrib(ih, value);
}

static char* cocoaClipboardGetFormatDataStringAttrib(Ihandle* ih)
{
  char* data = cocoaClipboardGetFormatDataAttrib(ih);
  if (!data)
  {
    return NULL;
  }

  int size = iupAttribGetInt(ih, "FORMATDATASIZE");
  data[size] = 0;
  return iupStrReturnStr(data);
}

static int cocoaClipboardSetFilesAttrib(Ihandle* ih, const char* value)
{
  NSPasteboard* paste_board = [NSPasteboard generalPasteboard];
  NSMutableArray* files;
  (void)ih;

  if (!value)
  {
    [paste_board clearContents];
    return 0;
  }

  files = [NSMutableArray array];
  for (NSString* path in [iupcocoaStrToNSString(value) componentsSeparatedByString:@"\n"])
  {
    if ([path isAbsolutePath])
#ifdef GNUSTEP
      [files addObject:path];
#else
      [files addObject:[NSURL fileURLWithPath:path]];
#endif
  }

  if ([files count] == 0)
    return 0;

  [paste_board clearContents];
#ifdef GNUSTEP
  [paste_board declareTypes:@[NSFilenamesPboardType] owner:nil];
  [paste_board setPropertyList:files forType:NSFilenamesPboardType];
#else
  [paste_board writeObjects:files];
#endif
  return 0;
}

static NSArray* cocoaClipboardReadFiles(void)
{
  NSPasteboard* paste_board = [NSPasteboard generalPasteboard];
#ifdef GNUSTEP
  if (![paste_board availableTypeFromArray:@[NSFilenamesPboardType]])
    return nil;
  return [paste_board propertyListForType:NSFilenamesPboardType];
#else
  NSMutableArray* files = [NSMutableArray array];
  NSArray* urls = [paste_board readObjectsForClasses:@[[NSURL class]] options:@{NSPasteboardURLReadingFileURLsOnlyKey: @YES}];
  for (NSURL* url in urls)
    [files addObject:[url path]];
  return files;
#endif
}

static char* cocoaClipboardGetFilesAttrib(Ihandle* ih)
{
  NSArray* files = cocoaClipboardReadFiles();
  (void)ih;

  if ([files count] == 0)
    return NULL;

  return iupStrReturnStr([[files componentsJoinedByString:@"\n"] UTF8String]);
}

static char* cocoaClipboardGetFilesAvailableAttrib(Ihandle* ih)
{
  NSPasteboard* paste_board = [NSPasteboard generalPasteboard];
  (void)ih;
#ifdef GNUSTEP
  return iupStrReturnBoolean([paste_board availableTypeFromArray:@[NSFilenamesPboardType]] != nil);
#else
  return iupStrReturnBoolean([paste_board canReadObjectForClasses:@[[NSURL class]] options:@{NSPasteboardURLReadingFileURLsOnlyKey: @YES}]);
#endif
}

@interface IupCocoaClipboardWatcher : NSObject
{
  NSInteger changeCount;
}
- (void)poll:(NSTimer*)timer;
@end

@implementation IupCocoaClipboardWatcher
- (instancetype)init
{
  self = [super init];
  if (self)
    changeCount = [[NSPasteboard generalPasteboard] changeCount];
  return self;
}

- (void)poll:(NSTimer*)timer
{
  NSInteger count = [[NSPasteboard generalPasteboard] changeCount];
  IFidle cb;
  (void)timer;

  if (count == changeCount)
    return;
  changeCount = count;

  cb = (IFidle)IupGetFunction("CLIPBOARDCHANGED_CB");
  if (cb && cb() == IUP_CLOSE)
    IupExitLoop();
}
@end

static IupCocoaClipboardWatcher* cocoa_clipboard_watcher = nil;
static NSTimer* cocoa_clipboard_timer = nil;

IUP_SDK_API void iupdrvSetClipboardChangedFunction(Icallback func)
{
  if (func && !cocoa_clipboard_timer)
  {
    cocoa_clipboard_watcher = [[IupCocoaClipboardWatcher alloc] init];
    cocoa_clipboard_timer = [NSTimer timerWithTimeInterval:0.5 target:cocoa_clipboard_watcher selector:@selector(poll:) userInfo:nil repeats:YES];
#ifdef GNUSTEP
    [[NSRunLoop currentRunLoop] addTimer:cocoa_clipboard_timer forMode:NSDefaultRunLoopMode];
#else
    [[NSRunLoop currentRunLoop] addTimer:cocoa_clipboard_timer forMode:NSRunLoopCommonModes];
#endif
  }
  else if (!func && cocoa_clipboard_timer)
  {
    [cocoa_clipboard_timer invalidate];
    cocoa_clipboard_timer = nil;
    [cocoa_clipboard_watcher release];
    cocoa_clipboard_watcher = nil;
  }
}

/******************************************************************************/

IUP_API Ihandle* IupClipboard(void)
{
  return IupCreate("clipboard");
}

Iclass* iupClipboardNewClass(void)
{
  Iclass* ic = iupClassNew(NULL);

  ic->name = "clipboard";
  ic->format = NULL;
  ic->nativetype = IUP_TYPEOTHER;
  ic->childtype = IUP_CHILDNONE;
  ic->is_interactive = 0;

  iupClassRegisterAttribute(ic, "TEXT", cocoaClipboardGetTextAttrib, cocoaClipboardSetTextAttrib, NULL, NULL, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TEXTAVAILABLE", cocoaClipboardGetTextAvailableAttrib, NULL, NULL, NULL, IUPAF_READONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "IMAGE", NULL, cocoaClipboardSetImageAttrib, NULL, NULL, IUPAF_IHANDLENAME|IUPAF_WRITEONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "NATIVEIMAGE", cocoaClipboardGetNativeImageAttrib, cocoaClipboardSetNativeImageAttrib, NULL, NULL, IUPAF_NO_STRING|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "IMAGEAVAILABLE", cocoaClipboardGetImageAvailableAttrib, NULL, NULL, NULL, IUPAF_READONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "NATIVEVECTORIMAGE", cocoaClipboardGetNativeVectorImageAttrib, cocoaClipboardSetNativeVectorImageAttrib, NULL, NULL, IUPAF_NO_STRING|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "PDFAVAILABLE", cocoaClipboardGetPDFAvailableAttrib, NULL, NULL, NULL, IUPAF_READONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SAVENATIVEVECTORIMAGE", NULL, cocoaClipboardSetSaveNativeVectorImageAttrib, NULL, NULL, IUPAF_WRITEONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "FILES", cocoaClipboardGetFilesAttrib, cocoaClipboardSetFilesAttrib, NULL, NULL, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FILESAVAILABLE", cocoaClipboardGetFilesAvailableAttrib, NULL, NULL, NULL, IUPAF_READONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "ADDFORMAT", NULL, cocoaClipboardSetAddFormatAttrib, NULL, NULL, IUPAF_WRITEONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FORMAT", NULL, NULL, NULL, NULL, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FORMATAVAILABLE", cocoaClipboardGetFormatAvailableAttrib, NULL, NULL, NULL, IUPAF_READONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FORMATDATA", cocoaClipboardGetFormatDataAttrib, cocoaClipboardSetFormatDataAttrib, NULL, NULL, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FORMATDATASTRING", cocoaClipboardGetFormatDataStringAttrib, cocoaClipboardSetFormatDataStringAttrib, NULL, NULL, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FORMATDATASIZE", NULL, NULL, NULL, NULL, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);

  return ic;
}
