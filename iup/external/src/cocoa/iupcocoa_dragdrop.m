/** \file
 * \brief Drag&Drop Functions
 *
 * See Copyright Notice in "iup.h"
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>

#ifndef GNUSTEP
#import <CoreServices/CoreServices.h>
#endif

#include "iup.h"
#include "iupcbs.h"

#include "iup_object.h"
#include "iup_str.h"
#include "iup_class.h"
#include "iup_attrib.h"
#include "iup_key.h"
#include "iup_image.h"

#include "iupcocoa_drv.h"
#include "iupcocoa_dragtype.h"
#import "iupcocoa_dragdrop.h"


const void* IUPSOURCEDRAG_ASSOCIATED_OBJ_KEY = @"IUPSOURCEDRAG_ASSOCIATED_OBJ_KEY";
const void* IUPTARGETDROP_ASSOCIATED_OBJ_KEY = @"IUPTARGETDROP_ASSOCIATED_OBJ_KEY";

@implementation IupTargetDropAssociatedData

- (void) dealloc
{
  [self setDropRegisteredTypes:nil];
  [self setIhandle:NULL];
  [self setDropTargetEnabled:false];
  [self setMainView:nil];
  [self setRootView:nil];
  [super dealloc];
}

@end

NSDragOperation cocoaTargetDropBaseDraggingUpdated(Ihandle* ih, id<NSDraggingInfo> the_sender)
{
  IFniis cbDropMotion = (IFniis)IupGetCallback(ih, "DROPMOTION_CB");
  if(cbDropMotion)
  {
    IupTargetDropAssociatedData* associated_data = cocoaTargetDropGetAssociatedData(ih);
    NSView* main_view = [associated_data mainView];
    if (!main_view)
    {
      return NSDragOperationNone;
    }

    NSPoint view_point = [main_view convertPoint:[the_sender draggingLocation] fromView:nil];

    if (![main_view isFlipped])
    {
      NSRect view_bounds = [main_view bounds];
      view_point.y = view_bounds.size.height - view_point.y;
    }

    char status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;

    NSEventModifierFlags modifier_flags = [[NSApp currentEvent] modifierFlags];
    if (modifier_flags & NSEventModifierFlagShift)
      iupKEY_SETSHIFT(status);
    if (modifier_flags & NSEventModifierFlagControl)
      iupKEY_SETCONTROL(status);
    if (modifier_flags & NSEventModifierFlagOption)
      iupKEY_SETALT(status);
    if (modifier_flags & NSEventModifierFlagCommand)
      iupKEY_SETSYS(status);

#ifndef GNUSTEP
    if (CGEventSourceButtonState(kCGEventSourceStateHIDSystemState, kCGMouseButtonLeft))
      iupKEY_SETBUTTON1(status);
    if (CGEventSourceButtonState(kCGEventSourceStateHIDSystemState, kCGMouseButtonRight))
      iupKEY_SETBUTTON3(status);
    if (CGEventSourceButtonState(kCGEventSourceStateHIDSystemState, kCGMouseButtonCenter))
      iupKEY_SETBUTTON2(status);
#endif

    cbDropMotion(ih, (int)view_point.x, (int)view_point.y, status);

    return [the_sender draggingSourceOperationMask];
  }

  return [the_sender draggingSourceOperationMask];
}

static NSString* iupcocoaGetFontStringFromFont(NSFont* ns_font)
{
  if (!ns_font)
  {
    return @"";
  }

  NSFontManager* font_manager = [NSFontManager sharedFontManager];
  NSFontTraitMask traits = [font_manager traitsOfFont:ns_font];

  NSMutableString* style_string = [NSMutableString string];
  if ((traits & NSBoldFontMask))
  {
    [style_string appendString:@"Bold "];
  }
  if ((traits & NSItalicFontMask))
  {
    [style_string appendString:@"Italic "];
  }

  NSString* final_style = [style_string stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceCharacterSet]];

  NSString* family_name = [ns_font familyName];
  double point_size = [ns_font pointSize];

  if ([final_style length] > 0)
  {
    return [NSString stringWithFormat:@"%@, %@ %g", family_name, final_style, point_size];
  }
  else
  {
    return [NSString stringWithFormat:@"%@, %g", family_name, point_size];
  }
}

/* AppKit rejects a type name that is not a UTI */
static NSString* cocoaDragDropTypeName(const char* name)
{
  if (iupStrEqualNoCase(name, "TEXT") || iupStrEqualNoCase(name, "UTF8_STRING") || iupStrEqualNoCase(name, "text/plain"))
    return NSPasteboardTypeString;
  if (iupStrEqualNoCase(name, "text/uri-list"))
    return NSPasteboardTypeFileURL;
  if (iupStrEqualNoCase(name, "text/html"))
    return NSPasteboardTypeHTML;
  if (iupStrEqualNoCase(name, "image/png"))
    return NSPasteboardTypePNG;
  if (iupStrEqualNoCase(name, "image/tiff"))
    return NSPasteboardTypeTIFF;
  if (iupStrEqualNoCase(name, "image/jpeg"))
    return @"public.jpeg";
  if (iupStrEqualNoCase(name, "image/gif"))
    return @"com.compuserve.gif";
  if (iupStrEqualNoCase(name, "image/bmp"))
    return @"com.microsoft.bmp";

  return iupcocoaDragTypeToUti(name);
}

static int cocoaDropCallbackWithImage(NSImage* ns_image, IFnsViii drop_data_callback, Ihandle* ih, NSPoint drop_point_iup)
{
  int w, h, bpp;
  iupdrvImageGetInfo(ns_image, &w, &h, &bpp);
  int bytes_per_row = iupcocoaImageCalculateBytesPerRow(w, bpp/8);
  size_t buffer_size = bytes_per_row * h;
  unsigned char* img_data = malloc(buffer_size);
  if (!img_data)
    return IUP_DEFAULT;
  iupdrvImageGetData(ns_image, img_data);

  char type_string[1024];
  snprintf(type_string, 1024, "IMAGE %d %d %d", w, h, bpp);
  int ret_val = drop_data_callback(ih, type_string, (void*)img_data, (int)buffer_size, (int)drop_point_iup.x, (int)drop_point_iup.y);

  free(img_data);
  return ret_val;
}

int cocoaTargetDropBasePerformDropCallback(Ihandle* ih, id<NSDraggingInfo> the_sender, NSPasteboard* paste_board, NSPoint drop_point)
{
  IFnsViii drop_data_callback = (IFnsViii)IupGetCallback(ih, "DROPDATA_CB");
  IFnsiii drop_files_callback = (IFnsiii)IupGetCallback(ih, "DROPFILES_CB");

  if(!drop_data_callback && !drop_files_callback)
  {
    return 0;
  }

  IupTargetDropAssociatedData* associated_data = cocoaTargetDropGetAssociatedData(ih);
  NSArray* drop_types = [associated_data dropRegisteredTypes];

  NSView* main_view = [associated_data mainView];
  NSPoint drop_point_iup = drop_point;
  if (main_view)
  {
    if (![main_view isFlipped])
    {
      drop_point_iup.y = [main_view bounds].size.height - drop_point.y;
    }
  }

  NSMutableArray* acceptable_classes = [NSMutableArray arrayWithCapacity:[drop_types count]];
  for(NSString* type_name in drop_types)
  {
    if([type_name isEqualToString:NSPasteboardTypeString])
    {
      [acceptable_classes addObject:[NSString class]];
    }
    else if([type_name isEqualToString:NSPasteboardTypeTIFF] || [type_name isEqualToString:NSPasteboardTypePNG])
    {
      [acceptable_classes addObject:[NSImage class]];
    }
    else if([type_name isEqualToString:NSPasteboardTypeRTF] || [type_name isEqualToString:NSPasteboardTypeRTFD] || [type_name isEqualToString:NSPasteboardTypeHTML])
    {
      [acceptable_classes addObject:[NSAttributedString class]];
    }
    else if([type_name isEqualToString:NSPasteboardTypeURL] || [type_name isEqualToString:NSPasteboardTypeFileURL])
    {
      [acceptable_classes addObject:[NSURL class]];
    }
    else
    {
      [acceptable_classes addObject:[NSPasteboardItem class]];
    }
  }

  NSArray* acceptable_drop_items = [paste_board readObjectsForClasses:acceptable_classes options:nil];

  if(drop_files_callback)
  {
    NSMutableArray* file_urls = [NSMutableArray array];
    for(id drop_item in acceptable_drop_items)
    {
      if([drop_item isKindOfClass:[NSURL class]])
      {
        NSURL* ns_url = (NSURL*)drop_item;
        if([ns_url isFileURL])
        {
          [file_urls addObject:ns_url];
        }
      }
    }

    if([file_urls count] > 0)
    {
      int total_files = (int)[file_urls count];
      for(int i = 0; i < total_files; i++)
      {
        NSURL* ns_url = file_urls[i];
        NSString* file_url_string = [ns_url path];
        const char* file_path = [file_url_string fileSystemRepresentation];
        if (drop_files_callback(ih, (char*)file_path, total_files - i - 1, (int)drop_point_iup.x, (int)drop_point_iup.y) == IUP_IGNORE)
        {
          break;
        }
      }
      return 1;
    }
  }

  if(!drop_data_callback)
  {
    return 0;
  }

  for(id drop_item in acceptable_drop_items)
  {
    int ret_val = IUP_DEFAULT;

    if([drop_item isKindOfClass:[NSImage class]])
    {
      ret_val = cocoaDropCallbackWithImage((NSImage*)drop_item, drop_data_callback, ih, drop_point_iup);
    }
    else if([drop_item isKindOfClass:[NSURL class]])
    {
      NSURL* ns_url = (NSURL*)drop_item;

      if([ns_url isFileURL])
      {
        NSString* file_url = [ns_url path];
        const char* file_path = [file_url fileSystemRepresentation];
        size_t buffer_size = strlen(file_path) + 1;
        ret_val = drop_data_callback(ih, "FILE", (void*)file_path, (int)buffer_size, (int)drop_point_iup.x, (int)drop_point_iup.y);
      }
      else
      {
        NSString* ns_string = [ns_url absoluteString];
        const char* c_str = [ns_string UTF8String];
        size_t buffer_size = strlen(c_str) + 1;
        ret_val = drop_data_callback(ih, "URL", (void*)c_str, (int)buffer_size, (int)drop_point_iup.x, (int)drop_point_iup.y);
      }
    }
    else if([drop_item isKindOfClass:[NSString class]])
    {
      NSString* ns_string = (NSString*)drop_item;
      const char* c_str = [ns_string UTF8String];
      size_t buffer_size = strlen(c_str) + 1;
      ret_val = drop_data_callback(ih, "TEXT", (void*)c_str, (int)buffer_size, (int)drop_point_iup.x, (int)drop_point_iup.y);
    }
    else if([drop_item isKindOfClass:[NSColor class]])
    {
      NSColor* ns_color = (NSColor*)drop_item;
      NSColor* rgb_color = [ns_color colorUsingColorSpace:[NSColorSpace genericRGBColorSpace]];
      int r = iupROUND([rgb_color redComponent] * 255.0);
      int g = iupROUND([rgb_color greenComponent] * 255.0);
      int b = iupROUND([rgb_color blueComponent] * 255.0);
      int a = iupROUND([rgb_color alphaComponent] * 255.0);

      char color_string[20];
      snprintf(color_string, 20, "%d %d %d %d", r, g, b, a);
      size_t buffer_size = strlen(color_string) + 1;
      ret_val = drop_data_callback(ih, "COLOR", (void*)color_string, (int)buffer_size, (int)drop_point_iup.x, (int)drop_point_iup.y);
    }
    else if([drop_item isKindOfClass:[NSFont class]])
    {
      NSFont* ns_font = (NSFont*)drop_item;
      NSString* ns_string = iupcocoaGetFontStringFromFont(ns_font);
      const char* c_str = [ns_string UTF8String];
      size_t buffer_size = strlen(c_str) + 1;
      ret_val = drop_data_callback(ih, "FONT", (void*)c_str, (int)buffer_size, (int)drop_point_iup.x, (int)drop_point_iup.y);
    }
    else
    {
      NSPasteboardItem* pasteboard_item = (NSPasteboardItem*)drop_item;
      NSString* best_type = [pasteboard_item availableTypeFromArray:drop_types];
      if(nil == best_type)
      {
        continue;
      }

      NSData* ns_data = [pasteboard_item dataForType:best_type];
      if(nil == ns_data)
      {
        continue;
      }

      if([best_type isEqualToString:NSPasteboardTypePNG] || [best_type isEqualToString:NSPasteboardTypeTIFF])
      {
        NSImage* ns_image = [[[NSImage alloc] initWithData:ns_data] autorelease];
        ret_val = cocoaDropCallbackWithImage(ns_image, drop_data_callback, ih, drop_point_iup);
      }
      else if([best_type isEqualToString:NSPasteboardTypeFileURL])
      {
        NSString* ns_string = [[[NSString alloc] initWithData:ns_data encoding:NSUTF8StringEncoding] autorelease];
        NSURL* ns_url = [[[NSURL alloc] initWithString:ns_string] autorelease];
        NSString* file_url = [ns_url path];
        const char* file_path = [file_url fileSystemRepresentation];
        size_t buffer_size = strlen(file_path) + 1;
        ret_val = drop_data_callback(ih, "FILE", (void*)file_path, (int)buffer_size, (int)drop_point_iup.x, (int)drop_point_iup.y);
      }
      else if([best_type isEqualToString:NSPasteboardTypeURL])
      {
        NSString* ns_string = [[[NSString alloc] initWithData:ns_data encoding:NSUTF8StringEncoding] autorelease];
        NSURL* ns_url = [[[NSURL alloc] initWithString:ns_string] autorelease];
        NSString* ns_string2 = [ns_url absoluteString];
        const char* c_str = [ns_string2 UTF8String];
        size_t buffer_size = strlen(c_str) + 1;
        ret_val = drop_data_callback(ih, "URL", (void*)c_str, (int)buffer_size, (int)drop_point_iup.x, (int)drop_point_iup.y);
      }
      else if([best_type isEqualToString:NSPasteboardTypeString] || [best_type isEqualToString:NSPasteboardTypeHTML] ||
              [best_type isEqualToString:NSPasteboardTypeTabularText] || [best_type isEqualToString:NSPasteboardTypeMultipleTextSelection])
      {
        NSString* ns_string = [[[NSString alloc] initWithData:ns_data encoding:NSUTF8StringEncoding] autorelease];
        const char* c_str = [ns_string UTF8String];
        size_t buffer_size = strlen(c_str) + 1;
        ret_val = drop_data_callback(ih, "TEXT", (void*)c_str, (int)buffer_size, (int)drop_point_iup.x, (int)drop_point_iup.y);
      }
      else if([best_type isEqualToString:NSPasteboardTypeColor])
      {
        NSError* error = nil;
        NSColor* ns_color = [NSKeyedUnarchiver unarchivedObjectOfClass:[NSColor class] fromData:ns_data error:&error];
        NSColor* rgb_color = [ns_color colorUsingColorSpace:[NSColorSpace genericRGBColorSpace]];
        int r = iupROUND([rgb_color redComponent] * 255.0);
        int g = iupROUND([rgb_color greenComponent] * 255.0);
        int b = iupROUND([rgb_color blueComponent] * 255.0);
        int a = iupROUND([rgb_color alphaComponent] * 255.0);

        char color_string[20];
        snprintf(color_string, 20, "%d %d %d %d", r, g, b, a);
        size_t buffer_size = strlen(color_string) + 1;
        ret_val = drop_data_callback(ih, "COLOR", (void*)color_string, (int)buffer_size, (int)drop_point_iup.x, (int)drop_point_iup.y);
      }
      else if([best_type isEqualToString:NSPasteboardTypeFont])
      {
        NSError* error = nil;
        NSFont* ns_font = [NSKeyedUnarchiver unarchivedObjectOfClass:[NSFont class] fromData:ns_data error:&error];
        NSString* ns_string = iupcocoaGetFontStringFromFont(ns_font);
        const char* c_str = [ns_string UTF8String];
        size_t buffer_size = strlen(c_str) + 1;
        ret_val = drop_data_callback(ih, "FONT", (void*)c_str, (int)buffer_size, (int)drop_point_iup.x, (int)drop_point_iup.y);
      }
      else
      {
        const void* data_buffer = [ns_data bytes];
        NSUInteger buffer_size = [ns_data length];
        char c_type_str[256];
        iupcocoaDragTypeFromUti(ih, "DROPTYPES", best_type, cocoaDragDropTypeName, c_type_str, sizeof(c_type_str));
        ret_val = drop_data_callback(ih, c_type_str, (void*)data_buffer, (int)buffer_size, (int)drop_point_iup.x, (int)drop_point_iup.y);
      }
    }

    if (ret_val == IUP_IGNORE)
      break;
  }

  return [acceptable_drop_items count] > 0;
}

int cocoaTargetDropFilesFromInfo(Ihandle* ih, id<NSDraggingInfo> the_sender, NSView* view)
{
  IFnsiii drop_files_callback = (IFnsiii)IupGetCallback(ih, "DROPFILES_CB");
  if(!drop_files_callback)
  {
    return 0;
  }

  NSArray* acceptable_drop_items = [[the_sender draggingPasteboard] readObjectsForClasses:@[[NSURL class]] options:nil];
  NSMutableArray* file_urls = [NSMutableArray array];
  for(id drop_item in acceptable_drop_items)
  {
    if([drop_item isKindOfClass:[NSURL class]] && [(NSURL*)drop_item isFileURL])
    {
      [file_urls addObject:drop_item];
    }
  }
  if([file_urls count] == 0)
  {
    return 0;
  }

  NSPoint drop_point = [view convertPoint:[the_sender draggingLocation] fromView:nil];
  if(![view isFlipped])
  {
    drop_point.y = [view bounds].size.height - drop_point.y;
  }

  int total_files = (int)[file_urls count];
  for(int i = 0; i < total_files; i++)
  {
    NSString* file_url_string = [(NSURL*)file_urls[i] path];
    const char* file_path = [file_url_string fileSystemRepresentation];
    if(drop_files_callback(ih, (char*)file_path, total_files - i - 1, (int)drop_point.x, (int)drop_point.y) == IUP_IGNORE)
    {
      break;
    }
  }
  return 1;
}

@implementation IupSourceDragAssociatedData

- (instancetype) init
{
  self = [super init];
  if(nil != self)
  {
    [self setDefaultFilePromiseName:@"IupDragDrop.iup"];
  }
  return self;
}

- (void) dealloc
{
  [self setIhandle:NULL];
  [self setDragSourceEnabled:false];
  [self setDragRegisteredTypes:nil];
  [self setDefaultFilePromiseName:nil];
  [self setMainView:nil];
  [self setRootView:nil];

  [super dealloc];
}

- (NSDragOperation) draggingSession:(NSDraggingSession*)dragging_session sourceOperationMaskForDraggingContext:(NSDraggingContext)dragging_context
{
  if(NSDraggingContextOutsideApplication == dragging_context)
  {
    return NSDragOperationCopy;
  }

  Ihandle* ih = [self ihandle];
  bool is_move = iupAttribGetBoolean(ih, "DRAGSOURCEMOVE");
  if(is_move)
  {
    return NSDragOperationMove | NSDragOperationCopy;
  }
  else
  {
    return NSDragOperationCopy;
  }
}

static void cocoaSourceDragProvideDataForTypeDefault(Ihandle* ih, NSPasteboard* paste_board, NSPasteboardItem* pasteboard_item, NSPasteboardType type_name, NSView* main_view, NSView* root_view)
{
  if([type_name isEqualToString:NSPasteboardTypeTIFF])
  {
    NSRect bounds_rect = [main_view bounds];
    NSData* pdf_data = [main_view dataWithPDFInsideRect:bounds_rect];
    NSImage* image_data = [[NSImage alloc] initWithData:pdf_data];
    [image_data autorelease];
    NSData* tiff_data = [image_data TIFFRepresentation];
    [pasteboard_item setData:tiff_data forType:type_name];
  }
  else if([type_name isEqualToString:NSPasteboardTypePNG])
  {
    NSRect bounds_rect = [main_view bounds];
    NSData* pdf_data = [main_view dataWithPDFInsideRect:bounds_rect];
    NSImage* image_data = [[NSImage alloc] initWithData:pdf_data];
    [image_data autorelease];
    NSData* tiff_data = [image_data TIFFRepresentation];
    NSBitmapImageRep* bitmap_rep = [[NSBitmapImageRep alloc] initWithData:tiff_data];
    [bitmap_rep autorelease];
    NSData* png_rep = [bitmap_rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];

    [pasteboard_item setData:png_rep forType:type_name];
  }
  else if([type_name isEqualToString:NSPasteboardTypeRTF] || [type_name isEqualToString:NSPasteboardTypeRTFD])
  {
    if([main_view respondsToSelector:@selector(attributedStringValue)])
    {
      NSAttributedString* attr_str = [(id)main_view attributedStringValue];
      NSError* error = nil;
      NSData* ns_data = [NSKeyedArchiver archivedDataWithRootObject:attr_str requiringSecureCoding:NO error:&error];
      if (ns_data)
        [pasteboard_item setData:ns_data forType:type_name];
    }
  }
  else if([type_name isEqualToString:NSPasteboardTypeHTML])
  {
    if([main_view respondsToSelector:@selector(stringValue)])
    {
      NSString* ns_string = [(id)main_view stringValue];
      [pasteboard_item setString:ns_string forType:type_name];
    }
  }
  else if([type_name isEqualToString:NSPasteboardTypeFileURL] || [type_name isEqualToString:NSPasteboardTypeURL])
  {
    if([main_view respondsToSelector:@selector(stringValue)])
    {
      NSString* ns_str = [(id)main_view stringValue];
      NSURL* ns_url = [NSURL URLWithString:ns_str];
      NSData* ns_data = [NSData dataWithContentsOfURL:ns_url];
      [pasteboard_item setData:ns_data forType:type_name];
    }
  }
  else if([type_name isEqualToString:NSPasteboardTypeTabularText] || [type_name isEqualToString:NSPasteboardTypeString] || [type_name isEqualToString:NSPasteboardTypeMultipleTextSelection])
  {
    if([main_view respondsToSelector:@selector(stringValue)])
    {
      NSString* ns_string = [(id)main_view stringValue];
      [pasteboard_item setString:ns_string forType:type_name];
    }
  }
  else if([type_name isEqualToString:NSPasteboardTypePDF])
  {
    NSRect bounds_rect = [main_view bounds];
    NSData* pdf_data = [main_view dataWithPDFInsideRect:bounds_rect];
    [pasteboard_item setData:pdf_data forType:type_name];
  }
  else if([type_name isEqualToString:NSPasteboardTypeColor])
  {
    NSColor* the_color = nil;
    if([main_view respondsToSelector:@selector(color)])
    {
      the_color = [(id)main_view color];
    }
    else if([main_view respondsToSelector:@selector(foregroundColor)])
    {
      the_color = [(id)main_view foregroundColor];
    }
    else if([main_view respondsToSelector:@selector(backgroundColor)])
    {
      the_color = [(id)main_view backgroundColor];
    }

    if(the_color)
    {
      NSError* error = nil;
      NSData* ns_data = [NSKeyedArchiver archivedDataWithRootObject:the_color requiringSecureCoding:NO error:&error];
      if (ns_data)
        [pasteboard_item setData:ns_data forType:type_name];
    }
  }
}

static void cocoaSourceDragProvideDataForTypeUser(Ihandle* ih, NSPasteboard* paste_board, NSPasteboardItem* pasteboard_item, NSPasteboardType type_name, NSView* main_view, NSView* root_view, void* data_buffer, int data_size)
{
  if([type_name isEqualToString:NSPasteboardTypeTIFF] || [type_name isEqualToString:NSPasteboardTypePNG])
  {
    bool found_image = false;
    NSString* ns_string = [[[NSString alloc] initWithBytes:data_buffer length:data_size encoding:NSUTF8StringEncoding] autorelease];
    if(nil != ns_string)
    {
      const char* c_string = [ns_string UTF8String];
      NSImage* ns_image = (NSImage*)iupImageGetImage(c_string, ih, 0, NULL);
      NSBitmapImageRep* bitmap_image = nil;
      if(ns_image && [[ns_image representations] count] > 0)
      {
        bitmap_image = (NSBitmapImageRep*)[[ns_image representations] objectAtIndex:0];
      }

      if(nil != bitmap_image)
      {
        found_image = true;
        NSData* ns_data_image = nil;
        if([type_name isEqualToString:NSPasteboardTypePNG])
        {
          ns_data_image = [bitmap_image representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
        }
        else
        {
          ns_data_image = [bitmap_image TIFFRepresentation];
        }
        [pasteboard_item setData:ns_data_image forType:type_name];
      }
    }

    if(!found_image)
    {
      NSData* ns_data = [NSData dataWithBytes:data_buffer length:data_size];
      [pasteboard_item setData:ns_data forType:type_name];
    }
  }
  else if([type_name isEqualToString:NSPasteboardTypeRTF] || [type_name isEqualToString:NSPasteboardTypeRTFD])
  {
    NSData* ns_data = [NSData dataWithBytes:data_buffer length:data_size];
    [pasteboard_item setData:ns_data forType:type_name];
  }
  else if([type_name isEqualToString:NSPasteboardTypeHTML] || [type_name isEqualToString:NSPasteboardTypeTabularText] || [type_name isEqualToString:NSPasteboardTypeString] || [type_name isEqualToString:NSPasteboardTypeMultipleTextSelection])
  {
    NSString* ns_string = [[NSString alloc] initWithBytes:data_buffer length:data_size encoding:NSUTF8StringEncoding];
    [ns_string autorelease];
    [pasteboard_item setString:ns_string forType:type_name];
  }
  else if([type_name isEqualToString:NSPasteboardTypeFileURL])
  {
    NSString* ns_string = [[NSString alloc] initWithBytes:data_buffer length:data_size encoding:NSUTF8StringEncoding];
    [ns_string autorelease];
    NSURL* ns_url = [NSURL fileURLWithPath:ns_string];
    NSData* ns_data = [NSData dataWithContentsOfURL:ns_url];
    [pasteboard_item setData:ns_data forType:type_name];
  }
  else if([type_name isEqualToString:NSPasteboardTypeURL])
  {
    NSString* ns_string = [[NSString alloc] initWithBytes:data_buffer length:data_size encoding:NSUTF8StringEncoding];
    [ns_string autorelease];
    NSURL* ns_url = [NSURL URLWithString:ns_string];
    NSData* ns_data = [NSData dataWithContentsOfURL:ns_url];
    [pasteboard_item setData:ns_data forType:type_name];
  }
  else if([type_name isEqualToString:NSPasteboardTypePDF])
  {
    NSData* ns_data = [NSData dataWithBytes:data_buffer length:data_size];
    [pasteboard_item setData:ns_data forType:type_name];
  }
  else if([type_name isEqualToString:NSPasteboardTypeFont])
  {
    /* the data buffer carries an Ihandle*, not the font bytes */
    if(data_size >= sizeof(intptr_t))
    {
      intptr_t int_ptr_for_iupfont = 0;
      memcpy(&int_ptr_for_iupfont, data_buffer, sizeof(intptr_t));
      Ihandle* iup_font = (Ihandle*)int_ptr_for_iupfont;

      IupCocoaFont* iup_cocoa_font = iupcocoaGetFont(iup_font);
      NSFont* cocoa_font = [iup_cocoa_font nativeFont];
      NSError* error = nil;
      NSData* ns_data = [NSKeyedArchiver archivedDataWithRootObject:cocoa_font requiringSecureCoding:NO error:&error];
      if (ns_data)
        [pasteboard_item setData:ns_data forType:type_name];
    }
  }
  else if([type_name isEqualToString:NSPasteboardTypeColor])
  {
    unsigned char r = 0, g = 0, b = 0, a = 255;
    int is_valid = iupStrToRGBA(data_buffer, &r, &g, &b, &a);
    if(1 != is_valid)
    {
      is_valid = iupStrToRGB(data_buffer, &r, &g, &b);
    }

    if(is_valid)
    {
      NSColor* the_color = [NSColor colorWithSRGBRed:r/255.0 green:g/255.0 blue:b/255.0 alpha:a/255.0];
      NSError* error = nil;
      NSData* ns_data = [NSKeyedArchiver archivedDataWithRootObject:the_color requiringSecureCoding:NO error:&error];
      if (ns_data)
        [pasteboard_item setData:ns_data forType:type_name];
    }
  }
  else
  {
    NSData* ns_data = [NSData dataWithBytes:data_buffer length:data_size];
    [pasteboard_item setData:ns_data forType:type_name];
  }
}

- (bool) usesFilePromise
{
  Ihandle* ih = [self ihandle];
  if(IupGetCallback(ih, "DRAGFILECREATENAME_CB"))
  {
    return true;
  }

  NSArray* registered_types = [self dragRegisteredTypes];
#ifndef GNUSTEP
  NSArray* file_promise_types = [NSFilePromiseReceiver readableDraggedTypes];
  NSSet* file_promise_set = [NSSet setWithArray:file_promise_types];

  for(NSString* a_type in registered_types)
  {
    if([file_promise_set containsObject:a_type])
    {
      return true;
    }
  }
#else
  (void)registered_types;
#endif
  return false;
}

- (void) pasteboard:(NSPasteboard*)paste_board item:(NSPasteboardItem*)pasteboard_item provideDataForType:(NSPasteboardType)type_name
{
  Ihandle* ih = [self ihandle];
  if(nil == ih)
  {
    return;
  }

  bool use_default_implementation = true;
  IFnsVi drag_data_callback = (IFnsVi)IupGetCallback(ih, "DRAGDATA_CB");
  IFns drag_data_size_callback = (IFns)IupGetCallback(ih, "DRAGDATASIZE_CB");
  void* data_buffer = NULL;

  if(drag_data_callback && drag_data_size_callback)
  {
    char c_type_name[256];
    iupcocoaDragTypeFromUti(ih, "DRAGTYPES", type_name, cocoaDragDropTypeName, c_type_name, sizeof(c_type_name));
    int data_size = drag_data_size_callback(ih, c_type_name);
    if(data_size > 0)
    {
      data_buffer = malloc(data_size);
      int ret_val = drag_data_callback(ih, c_type_name, data_buffer, data_size);

      if(IUP_IGNORE == ret_val)
      {
        free(data_buffer);
        data_buffer = NULL;
      }
      else if(IUP_CONTINUE == ret_val)
      {
        free(data_buffer);
        data_buffer = NULL;
        use_default_implementation = true;
      }
      else
      {
        use_default_implementation = false;
      }

      if(!use_default_implementation)
      {
        NSView* main_view = [self mainView];
        NSView* root_view = [self rootView];
        cocoaSourceDragProvideDataForTypeUser(ih, paste_board, pasteboard_item, type_name, main_view, root_view, data_buffer, data_size);

        free(data_buffer);
        data_buffer = NULL;
      }
    }
  }

  if(use_default_implementation)
  {
    NSView* main_view = [self mainView];
    NSView* root_view = [self rootView];
    cocoaSourceDragProvideDataForTypeDefault(ih, paste_board, pasteboard_item, type_name, main_view, root_view);
  }
}

- (NSPasteboardItem*) defaultPasteboardItem
{
  NSArray* registered_types = [self dragRegisteredTypes];

  if([registered_types count] > 0)
  {
    id return_item = nil;
#ifndef GNUSTEP
    bool wants_file_promise = [self usesFilePromise];
    if(wants_file_promise)
    {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
      NSFilePromiseProvider* promise_provider = [[NSFilePromiseProvider alloc] initWithFileType:(NSString*)kUTTypeData delegate:self];
#pragma clang diagnostic pop
      [promise_provider autorelease];
      return_item = promise_provider;
    }
    else
#endif
    {
      NSPasteboardItem* pasteboard_item = [[NSPasteboardItem alloc] init];
      [pasteboard_item autorelease];
      [pasteboard_item setDataProvider:self forTypes:registered_types];
      return_item = pasteboard_item;
    }
    return return_item;
  }
  return nil;
}

#ifndef GNUSTEP
- (NSDraggingItem*) defaultDraggingItem
{
  NSView* main_view = [self mainView];
  Ihandle* ih = [self ihandle];

  NSDraggingItem* dragging_item = nil;
  NSPasteboardItem* pasteboard_item = [self defaultPasteboardItem];

  if(nil != pasteboard_item)
  {
    dragging_item = [[NSDraggingItem alloc] initWithPasteboardWriter:pasteboard_item];
    [dragging_item autorelease];

    NSImage* drag_image = nil;

    bool is_move = iupAttribGetBoolean(ih, "DRAGSOURCEMOVE");
    char* drag_cursor_name = NULL;

    if (!is_move)
    {
      drag_cursor_name = iupAttribGet(ih, "DRAGCURSORCOPY");
    }

    if (!drag_cursor_name)
    {
      drag_cursor_name = iupAttribGet(ih, "DRAGCURSOR");
    }

    if(drag_cursor_name)
    {
      drag_image = (NSImage*)iupImageGetImage(drag_cursor_name, ih, 0, NULL);
    }

    if(!drag_image && main_view)
    {
      NSRect view_bounds = [main_view bounds];
      if(view_bounds.size.width > 0 && view_bounds.size.height > 0)
      {
        NSBitmapImageRep* bitmap_rep = [main_view bitmapImageRepForCachingDisplayInRect:view_bounds];
        if(bitmap_rep)
        {
          [main_view cacheDisplayInRect:view_bounds toBitmapImageRep:bitmap_rep];
          drag_image = [[[NSImage alloc] initWithSize:view_bounds.size] autorelease];
          [drag_image addRepresentation:bitmap_rep];
        }
      }
    }

    if(drag_image)
    {
      NSRect image_rect = NSMakeRect(0, 0, [drag_image size].width, [drag_image size].height);
      [dragging_item setDraggingFrame:image_rect contents:drag_image];
    }
    else
    {
      [dragging_item setDraggingFrame:NSMakeRect(0, 0, 16, 16) contents:nil];
    }
  }
  return dragging_item;
}

- (NSString*) filePromiseProvider:(NSFilePromiseProvider*)file_promise_provider fileNameForType:(NSString*)file_type
{
  Ihandle* ih = [self ihandle];
  IFnssi file_promise_name_callback = (IFnssi)IupGetCallback(ih, "DRAGFILECREATENAME_CB");
  if(NULL == file_promise_name_callback)
  {
    return [self defaultFilePromiseName];
  }

  char file_buffer[PATH_MAX] = { '\0' };
  const char* c_file_type = [file_type UTF8String];
  int ret_val = file_promise_name_callback(ih, (char*)c_file_type, file_buffer, PATH_MAX);

  if(IUP_CONTINUE == ret_val)
  {
    return [self defaultFilePromiseName];
  }

  return iupcocoaStrToNSString(file_buffer);
}

static bool cocoaSourceDragDoDefaultFileCreate(NSFilePromiseProvider* file_promise_provider, NSURL* write_url)
{
  id the_object = [file_promise_provider userInfo];
  bool did_handle = false;
  if(the_object != nil)
  {
    did_handle = true;

    if([the_object isKindOfClass:[NSImage class]])
    {
      NSImage* the_image = the_object;
      NSData* tiff_rep = [the_image TIFFRepresentation];
      NSBitmapImageRep* bitmap_rep = [[NSBitmapImageRep alloc] initWithData:tiff_rep];
      [bitmap_rep autorelease];
      NSData* png_rep = [bitmap_rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
      [png_rep writeToURL:write_url atomically:NO];
    }
    else if([the_object isKindOfClass:[NSURL class]])
    {
      NSURL* ns_url = (NSURL*)the_object;
      NSString* ns_string = [ns_url absoluteString];
      [ns_string writeToURL:write_url atomically:NO encoding:NSUTF8StringEncoding error:nil];
    }
    else if([the_object isKindOfClass:[NSAttributedString class]])
    {
      NSAttributedString* ns_attributed_string = (NSAttributedString*)the_object;
      NSData* ns_data = [ns_attributed_string RTFFromRange:NSMakeRange(0, [ns_attributed_string length]) documentAttributes:@{}];
      [ns_data writeToURL:write_url atomically:NO];
    }
    else if([the_object isKindOfClass:[NSString class]])
    {
      NSString* ns_string = (NSString*)the_object;
      [ns_string writeToURL:write_url atomically:NO encoding:NSUTF8StringEncoding error:nil];
    }
    else if([the_object isKindOfClass:[NSData class]])
    {
      NSData* ns_data = (NSData*)the_object;
      [ns_data writeToURL:write_url atomically:NO];
    }
    else if([the_object isKindOfClass:[NSFont class]])
    {
      NSFont* ns_font = (NSFont*)the_object;
      NSString* ns_string = iupcocoaGetFontStringFromFont(ns_font);
      [ns_string writeToURL:write_url atomically:NO encoding:NSUTF8StringEncoding error:nil];
    }
    else if([the_object isKindOfClass:[NSColor class]])
    {
      NSColor* ns_color = (NSColor*)the_object;
      NSColor* rgb_color = [ns_color colorUsingColorSpace:[NSColorSpace genericRGBColorSpace]];
      int r = iupROUND([rgb_color redComponent] * 255.0);
      int g = iupROUND([rgb_color greenComponent] * 255.0);
      int b = iupROUND([rgb_color blueComponent] * 255.0);
      int a = iupROUND([rgb_color alphaComponent] * 255.0);
      NSString* ns_string = [NSString stringWithFormat:@"%d %d %d %d", r, g, b, a];
      [ns_string writeToURL:write_url atomically:NO encoding:NSUTF8StringEncoding error:nil];
    }
    else
    {
      did_handle = false;
    }
  }
  return did_handle;
}

- (void) filePromiseProvider:(NSFilePromiseProvider*)file_promise_provider writePromiseToURL:(NSURL*)write_url completionHandler:(void (^)(NSError* errorOrNil))completion_handler
{
  Ihandle* ih = [self ihandle];
  IFns file_create_callback = (IFns)IupGetCallback(ih, "DRAGFILECREATE_CB");

  if(NULL == file_create_callback)
  {
    cocoaSourceDragDoDefaultFileCreate(file_promise_provider, write_url);
    completion_handler(nil);
    return;
  }

  NSString* file_url = [write_url path];
  const char* file_path = [file_url fileSystemRepresentation];
  int ret_val = file_create_callback(ih, (char*)file_path);

  if(IUP_CONTINUE == ret_val)
  {
    cocoaSourceDragDoDefaultFileCreate(file_promise_provider, write_url);
  }

  completion_handler(nil);
}
#endif /* !GNUSTEP */

#ifdef GNUSTEP
- (NSDragOperation) draggingSourceOperationMaskForLocal:(BOOL)is_local
{
  if (!is_local)
    return NSDragOperationCopy;

  return iupAttribGetBoolean([self ihandle], "DRAGSOURCEMOVE") ? (NSDragOperationMove | NSDragOperationCopy) : NSDragOperationCopy;
}

- (void) draggedImage:(NSImage*)dragged_image endedAt:(NSPoint)screen_point operation:(NSDragOperation)drag_operation
{
  (void)dragged_image;
  (void)screen_point;
  cocoaSourceDragAppEnded([self ihandle], drag_operation);
}
#endif

- (void) draggingSession:(NSDraggingSession*)dragging_session willBeginAtPoint:(NSPoint)screen_point
{
  (void)dragging_session;
  (void)screen_point;
}

- (void) draggingSession:(NSDraggingSession*)dragging_session endedAtPoint:(NSPoint)screen_point operation:(NSDragOperation)drag_operation
{
  Ihandle* ih = [self ihandle];
  IFni call_back = (IFni)IupGetCallback(ih, "DRAGEND_CB");
  if(NULL != call_back)
  {
    /* action: 1 = move, 0 = copy, -1 = aborted */
    int action_val = 0;
    if(NSDragOperationNone == drag_operation)
    {
      action_val = -1;
    }
    else if(NSDragOperationCopy == drag_operation)
    {
      action_val = 0;
    }
    else if(NSDragOperationMove == drag_operation)
    {
      action_val = 1;
    }
    else
    {
      action_val = (int)drag_operation;
    }
    call_back(ih, action_val);
  }
}

@end

static NSMutableArray* cocoaParseDragDropTypes(const char* value)
{
  NSMutableArray* array_of_types = [NSMutableArray array];
  char value_copy[256];
  char value_temp1[256];
  char value_temp2[256];

  iupStrCopyN(value_copy, sizeof(value_copy), value);
  while (iupStrToStrStr(value_copy, value_temp1, sizeof(value_temp1), value_temp2, sizeof(value_temp2), ',') > 0)
  {
    NSString* type_string = cocoaDragDropTypeName(value_temp1);
    if ([type_string length] > 0)
      [array_of_types addObject:type_string];

    if (iupStrEqualNoCase(value_temp2, value_temp1))
      break;

    iupStrCopyN(value_copy, sizeof(value_copy), value_temp2);
  }

  return array_of_types;
}

IupTargetDropAssociatedData* cocoaTargetDropCreateAssociatedData(Ihandle* ih, NSView* main_view, NSView* root_view)
{
  if(!ih || !ih->handle)
  {
    return nil;
  }
  IupTargetDropAssociatedData* drag_drop_data = [[IupTargetDropAssociatedData alloc] init];
  [drag_drop_data autorelease];
  objc_setAssociatedObject(ih->handle, IUPTARGETDROP_ASSOCIATED_OBJ_KEY, (id)drag_drop_data, OBJC_ASSOCIATION_RETAIN_NONATOMIC);

  [drag_drop_data setIhandle:ih];
  [drag_drop_data setMainView:main_view];
  [drag_drop_data setRootView:root_view];

  return drag_drop_data;
}

void cocoaTargetDropDestroyAssociatedData(Ihandle* ih)
{
  if(!ih || !ih->handle)
  {
    return;
  }
  IupTargetDropAssociatedData* drag_drop_data = cocoaTargetDropGetAssociatedData(ih);
  [drag_drop_data setIhandle:nil];
  [drag_drop_data setMainView:nil];
  [drag_drop_data setRootView:nil];

  objc_setAssociatedObject(ih->handle, IUPTARGETDROP_ASSOCIATED_OBJ_KEY, nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

IupTargetDropAssociatedData* cocoaTargetDropGetAssociatedData(Ihandle* ih)
{
  if(!ih || !ih->handle)
  {
    return nil;
  }
  IupTargetDropAssociatedData* drag_drop_data = (IupTargetDropAssociatedData*)objc_getAssociatedObject((id)ih->handle, IUPTARGETDROP_ASSOCIATED_OBJ_KEY);
  return drag_drop_data;
}

static void cocoaTargetDropRegisterTypes(id the_object, IupTargetDropAssociatedData* drag_drop_data, NSArray* array_of_types)
{
  if(![the_object respondsToSelector:@selector(registerForDraggedTypes:)])
    return;

  NSMutableArray* all_types = [NSMutableArray arrayWithArray:array_of_types];
  NSArray* app_types = [drag_drop_data dropRegisteredTypes];

  /* keep the types the control registered itself */
  for(NSString* type_name in [the_object registeredDraggedTypes])
  {
    if(![app_types containsObject:type_name] && ![all_types containsObject:type_name])
      [all_types addObject:type_name];
  }

  [the_object registerForDraggedTypes:all_types];
}

static int cocoaTargetDropSetDropTypesAttrib(Ihandle* ih, const char* value)
{
  IupTargetDropAssociatedData* drag_drop_data = cocoaTargetDropGetAssociatedData(ih);
  id the_object = [drag_drop_data mainView];
  if(!the_object)
    the_object = ih->handle;

  if(NULL != value)
  {
    NSMutableArray* array_of_types = cocoaParseDragDropTypes(value);

    if ([array_of_types count] > 0)
    {
      if ([[drag_drop_data dropRegisteredTypes] containsObject:NSPasteboardTypeFileURL] &&
          ![array_of_types containsObject:NSPasteboardTypeFileURL])
        [array_of_types addObject:NSPasteboardTypeFileURL];

      if([drag_drop_data isDropTargetEnabled])
      {
        cocoaTargetDropRegisterTypes(the_object, drag_drop_data, array_of_types);
      }

      [drag_drop_data setDropRegisteredTypes:array_of_types];
    }
  }
  else
  {
    if([the_object respondsToSelector:@selector(unregisterDraggedTypes)])
    {
      [the_object unregisterDraggedTypes];
    }
    [drag_drop_data setDropRegisteredTypes:nil];
  }
  return 1;
}

int cocoaTargetDropSetDropTargetAttrib(Ihandle* ih, const char* value)
{
  IupTargetDropAssociatedData* drag_drop_data = cocoaTargetDropGetAssociatedData(ih);
  id the_object = [drag_drop_data mainView];
  if(!the_object)
    the_object = ih->handle;
  if(iupStrBoolean(value))
  {
    [drag_drop_data setDropTargetEnabled:true];
    NSArray* array_of_types = [drag_drop_data dropRegisteredTypes];
    if (array_of_types && [array_of_types count] > 0)
    {
      cocoaTargetDropRegisterTypes(the_object, drag_drop_data, array_of_types);
    }
  }
  else
  {
    [drag_drop_data setDropTargetEnabled:false];
    if([the_object respondsToSelector:@selector(unregisterDraggedTypes)])
    {
      [the_object unregisterDraggedTypes];
    }
  }
  return 1;
}

int cocoaTargetDropAppTypeAvailable(Ihandle* ih, NSPasteboard* paste_board)
{
  IupTargetDropAssociatedData* associated_data = cocoaTargetDropGetAssociatedData(ih);
  if (![associated_data isDropTargetEnabled])
    return 0;

  return [paste_board availableTypeFromArray:[associated_data dropRegisteredTypes]] != nil;
}

NSDragOperation cocoaTargetDropOperationForInfo(id<NSDraggingInfo> the_sender)
{
  NSDragOperation source_mask = [the_sender draggingSourceOperationMask];
  int is_copy = ([NSEvent modifierFlags] & NSEventModifierFlagOption) != 0;

  if (!is_copy && (source_mask & NSDragOperationMove))
    return NSDragOperationMove;
  if (source_mask & NSDragOperationCopy)
    return NSDragOperationCopy;

  return NSDragOperationNone;
}

static int cocoaSetDropFilesTargetAttrib(Ihandle* ih, const char* value)
{
  if (iupStrBoolean(value))
  {
    IupTargetDropAssociatedData* drag_drop_data = cocoaTargetDropGetAssociatedData(ih);
    NSMutableArray* array_of_types = [NSMutableArray arrayWithArray:[drag_drop_data dropRegisteredTypes]];
    id the_object = [drag_drop_data mainView];
    if (!the_object)
      the_object = ih->handle;

    if (![array_of_types containsObject:NSPasteboardTypeFileURL])
      [array_of_types addObject:NSPasteboardTypeFileURL];

    cocoaTargetDropRegisterTypes(the_object, drag_drop_data, array_of_types);
    [drag_drop_data setDropRegisteredTypes:array_of_types];

    cocoaTargetDropSetDropTargetAttrib(ih, "YES");
  }
  else
  {
    cocoaTargetDropSetDropTargetAttrib(ih, "NO");
  }
  return 1;
}

IupSourceDragAssociatedData* cocoaSourceDragCreateAssociatedData(Ihandle* ih, NSView* main_view, NSView* root_view)
{
  if(!ih || !ih->handle)
  {
    return nil;
  }
  IupSourceDragAssociatedData* drag_drop_data = [[IupSourceDragAssociatedData alloc] init];
  [drag_drop_data autorelease];
  objc_setAssociatedObject(ih->handle, IUPSOURCEDRAG_ASSOCIATED_OBJ_KEY, (id)drag_drop_data, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
  [drag_drop_data setIhandle:ih];
  [drag_drop_data setMainView:main_view];
  [drag_drop_data setRootView:root_view];
  return drag_drop_data;
}

void cocoaSourceDragDestroyAssociatedData(Ihandle* ih)
{
  if(!ih || !ih->handle)
  {
    return;
  }
  IupSourceDragAssociatedData* drag_drop_data = cocoaSourceDragGetAssociatedData(ih);
  [drag_drop_data setIhandle:nil];
  [drag_drop_data setMainView:nil];
  [drag_drop_data setRootView:nil];

  objc_setAssociatedObject(ih->handle, IUPSOURCEDRAG_ASSOCIATED_OBJ_KEY, nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

IupSourceDragAssociatedData* cocoaSourceDragGetAssociatedData(Ihandle* ih)
{
  if(!ih || !ih->handle)
  {
    return nil;
  }
  IupSourceDragAssociatedData* drag_drop_data = (IupSourceDragAssociatedData*)objc_getAssociatedObject((id)ih->handle, IUPSOURCEDRAG_ASSOCIATED_OBJ_KEY);
  return drag_drop_data;
}

int cocoaSourceDragSetDragSourceAttrib(Ihandle* ih, const char* value)
{
  IupSourceDragAssociatedData* drag_drop_data = cocoaSourceDragGetAssociatedData(ih);
  if(iupStrBoolean(value))
  {
    [drag_drop_data setDragSourceEnabled:true];
  }
  else
  {
    [drag_drop_data setDragSourceEnabled:false];
  }
  return 0;
}

static int cocoaSourceDragSetDragTypesAttrib(Ihandle* ih, const char* value)
{
  IupSourceDragAssociatedData* drag_drop_data = cocoaSourceDragGetAssociatedData(ih);
  if(value)
  {
    NSMutableArray* array_of_types = cocoaParseDragDropTypes(value);

    NSUInteger idx = [array_of_types indexOfObject:@"FILEPROMISE"];
    if (idx != NSNotFound)
    {
      [array_of_types removeObjectAtIndex:idx];
#ifndef GNUSTEP
      NSArray* file_promise_types = [NSFilePromiseReceiver readableDraggedTypes];
      [array_of_types addObjectsFromArray:file_promise_types];
#endif
    }

    if ([array_of_types count] > 0)
    {
      [drag_drop_data setDragRegisteredTypes:array_of_types];
    }
  }
  else
  {
    [drag_drop_data setDragRegisteredTypes:nil];
  }
  return 1;
}

static NSArray<NSString*>* cocoaSourceDragAppTypes(Ihandle* ih, int x, int y)
{
  IupSourceDragAssociatedData* drag_source_data = cocoaSourceDragGetAssociatedData(ih);
  if (![drag_source_data isDragSourceEnabled])
    return nil;

  NSArray<NSString*>* registered_types = [drag_source_data dragRegisteredTypes];
  if ([registered_types count] == 0)
    return nil;

  if (!IupGetCallback(ih, "DRAGDATASIZE_CB") || !IupGetCallback(ih, "DRAGDATA_CB"))
    return nil;

  IFnii cbDragBegin = (IFnii)IupGetCallback(ih, "DRAGBEGIN_CB");
  if (cbDragBegin && cbDragBegin(ih, x, y) == IUP_IGNORE)
    return nil;

  return registered_types;
}

static NSData* cocoaSourceDragAppData(Ihandle* ih, NSString* type_name)
{
  IFns cbDragDataSize = (IFns)IupGetCallback(ih, "DRAGDATASIZE_CB");
  IFnsVi cbDragData = (IFnsVi)IupGetCallback(ih, "DRAGDATA_CB");

  char c_type_name[256];
  iupcocoaDragTypeFromUti(ih, "DRAGTYPES", type_name, cocoaDragDropTypeName, c_type_name, sizeof(c_type_name));
  int data_size = cbDragDataSize(ih, c_type_name);
  if (data_size <= 0)
    return nil;

  void* data_buffer = malloc(data_size);
  if (!data_buffer)
    return nil;

  NSData* ns_data = nil;
  if (cbDragData(ih, c_type_name, data_buffer, data_size) != IUP_IGNORE)
    ns_data = [NSData dataWithBytes:data_buffer length:data_size];

  free(data_buffer);
  return ns_data;
}

NSPasteboardItem* cocoaSourceDragAppPasteboardItem(Ihandle* ih, int x, int y)
{
  NSArray<NSString*>* registered_types = cocoaSourceDragAppTypes(ih, x, y);
  if (!registered_types)
    return nil;

  NSPasteboardItem* pasteboard_item = [[[NSPasteboardItem alloc] init] autorelease];
  bool wrote_any = false;

  for (NSString* type_name in registered_types)
  {
    NSData* ns_data = cocoaSourceDragAppData(ih, type_name);

    /* AppKit throws on a drag with no pasteboard data */
    if (ns_data && [pasteboard_item setData:ns_data forType:type_name])
      wrote_any = true;
  }

  return wrote_any ? pasteboard_item : nil;
}

int cocoaSourceDragAppWritePasteboard(Ihandle* ih, NSPasteboard* paste_board, int x, int y)
{
  NSArray<NSString*>* registered_types = cocoaSourceDragAppTypes(ih, x, y);
  if (!registered_types)
    return 0;

  [paste_board declareTypes:registered_types owner:nil];

  int wrote_any = 0;
  for (NSString* type_name in registered_types)
  {
    NSData* ns_data = cocoaSourceDragAppData(ih, type_name);
    if (!ns_data)
      continue;

#ifdef GNUSTEP
    /* GNUstep reads the string type back as a serialised property list */
    if ([type_name isEqualToString:NSPasteboardTypeString])
    {
      const char* bytes = (const char*)[ns_data bytes];
      NSString* ns_string = [[[NSString alloc] initWithBytes:bytes length:strnlen(bytes, [ns_data length]) encoding:NSUTF8StringEncoding] autorelease];
      if (ns_string && [paste_board setString:ns_string forType:type_name])
        wrote_any = 1;
      continue;
    }
#endif

    if ([paste_board setData:ns_data forType:type_name])
      wrote_any = 1;
  }

  return wrote_any;
}

void cocoaSourceDragAppEnded(Ihandle* ih, NSDragOperation drag_operation)
{
  IFni cbDragEnd = (IFni)IupGetCallback(ih, "DRAGEND_CB");
  if (!cbDragEnd)
    return;

  if (NSDragOperationMove == (drag_operation & NSDragOperationMove))
    cbDragEnd(ih, 1);
  else if (NSDragOperationCopy == (drag_operation & NSDragOperationCopy))
    cbDragEnd(ih, 0);
  else
    cbDragEnd(ih, -1);
}

#ifdef GNUSTEP
static NSImage* cocoaSourceDragImage(Ihandle* ih)
{
  char* drag_cursor_name = NULL;

  if (!iupAttribGetBoolean(ih, "DRAGSOURCEMOVE"))
    drag_cursor_name = iupAttribGet(ih, "DRAGCURSORCOPY");
  if (!drag_cursor_name)
    drag_cursor_name = iupAttribGet(ih, "DRAGCURSOR");

  if (drag_cursor_name)
  {
    NSImage* drag_image = (NSImage*)iupImageGetImage(drag_cursor_name, ih, 0, NULL);
    if (drag_image)
      return drag_image;
  }

  NSImage* drag_image = [[[NSImage alloc] initWithSize:NSMakeSize(16, 16)] autorelease];
  [drag_image lockFocus];
  [[NSColor colorWithCalibratedWhite:0.4 alpha:0.6] set];
  NSRectFill(NSMakeRect(0, 0, 16, 16));
  [drag_image unlockFocus];

  return drag_image;
}
#endif

static int cocoaSourceDragSetDragStartAttrib(Ihandle* ih, const char* value)
{
  int x, y;

  if (!iupStrToIntInt(value, &x, &y, ','))
    return 0;

  IupSourceDragAssociatedData* drag_source_data = cocoaSourceDragGetAssociatedData(ih);
  if (![drag_source_data isDragSourceEnabled])
    return 0;

  NSView* main_view = [drag_source_data mainView];
  if (!main_view)
    return 0;

#ifndef GNUSTEP
  IFnii cbDragBegin = (IFnii)IupGetCallback(ih, "DRAGBEGIN_CB");
  if (cbDragBegin)
  {
    if (cbDragBegin(ih, x, y) == IUP_IGNORE)
      return 0;
  }

  NSDraggingItem* dragging_item = [drag_source_data defaultDraggingItem];
  if (!dragging_item)
    return 0;

  NSPoint view_point = NSMakePoint(x, y);

  if (![main_view isFlipped])
  {
    NSRect view_bounds = [main_view bounds];
    view_point.y = view_bounds.size.height - y;
  }

  NSPoint window_point = [main_view convertPoint:view_point toView:nil];

  NSEvent* the_event = [[NSApplication sharedApplication] currentEvent];

  if (!the_event ||
      (the_event.type != NSEventTypeLeftMouseDown &&
       the_event.type != NSEventTypeLeftMouseDragged &&
       the_event.type != NSEventTypeRightMouseDown &&
       the_event.type != NSEventTypeRightMouseDragged))
  {
    NSWindow* window = [main_view window];
    if (!window)
      return 0;

    NSTimeInterval timestamp = [[NSProcessInfo processInfo] systemUptime];

    the_event = [NSEvent mouseEventWithType:NSEventTypeLeftMouseDragged
                                   location:window_point
                              modifierFlags:0
                                  timestamp:timestamp
                               windowNumber:[window windowNumber]
                                    context:nil
                                eventNumber:0
                                 clickCount:1
                                   pressure:1.0];
  }

  [main_view beginDraggingSessionWithItems:@[dragging_item] event:the_event source:drag_source_data];
#else
  NSEvent* the_event = [[NSApplication sharedApplication] currentEvent];
  if (!the_event)
    return 0;

  NSPasteboard* paste_board = [NSPasteboard pasteboardWithName:NSDragPboard];
  if (!cocoaSourceDragAppWritePasteboard(ih, paste_board, x, y))
    return 0;

  NSPoint view_point = NSMakePoint(x, y);
  if (![main_view isFlipped])
  {
    NSRect view_bounds = [main_view bounds];
    view_point.y = view_bounds.size.height - y;
  }

  [main_view dragImage:cocoaSourceDragImage(ih)
                    at:view_point
                offset:NSMakeSize(0, 0)
                 event:the_event
            pasteboard:paste_board
                source:drag_source_data
             slideBack:YES];
#endif

  return 0;
}

IUP_SDK_API void iupdrvRegisterDragDropAttrib(Iclass* ic)
{
  iupClassRegisterCallback(ic, "DRAGBEGIN_CB", "ii");
  iupClassRegisterCallback(ic, "DRAGDATA_CB", "sVi");
  iupClassRegisterCallback(ic, "DRAGDATASIZE_CB", "s");
  iupClassRegisterCallback(ic, "DRAGEND_CB", "i");
  iupClassRegisterCallback(ic, "DRAGFILECREATE_CB", "s");
  iupClassRegisterCallback(ic, "DRAGFILECREATENAME_CB", "ssi");

  iupClassRegisterCallback(ic, "DROPFILES_CB", "siii");
  iupClassRegisterCallback(ic, "DROPDATA_CB", "sViii");
  iupClassRegisterCallback(ic, "DROPMOTION_CB", "iis");

  iupClassRegisterAttribute(ic, "DRAGCURSOR", NULL, NULL, NULL, NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "DRAGCURSORCOPY", NULL, NULL, NULL, NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "DRAGSTART", NULL, cocoaSourceDragSetDragStartAttrib, NULL, NULL, IUPAF_WRITEONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "DRAGSOURCE", NULL, cocoaSourceDragSetDragSourceAttrib, NULL, NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "DRAGSOURCEMOVE", NULL, NULL, NULL, NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "DRAGTYPES", NULL, cocoaSourceDragSetDragTypesAttrib, NULL, NULL, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "DRAGDROP", NULL, cocoaSetDropFilesTargetAttrib, NULL, NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "DROPFILESTARGET", NULL, cocoaSetDropFilesTargetAttrib, NULL, NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "DROPTARGET", NULL, cocoaTargetDropSetDropTargetAttrib, NULL, NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "DROPTYPES", NULL, cocoaTargetDropSetDropTypesAttrib, NULL, NULL, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);

}
