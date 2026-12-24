/** \file
 * \brief Table Control for Cocoa
 *
 * See Copyright Notice in "iup.h"
 */

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

#include "iup.h"
#include "iupcbs.h"

#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_drv.h"
#include "iup_drvfont.h"
#include "iup_key.h"
#include "iup_image.h"
#include "iup_table.h"

#include "iupcocoa_drv.h"
#include "iupcocoa_dragdrop.h"


@class IupCocoaTableDataSource;
@class IupCocoaTableDelegate;
@class IupCocoaTableView;

static const void* IUP_COCOA_TABLE_DATASOURCE_KEY = "IUP_COCOA_TABLE_DATASOURCE_KEY";
static const void* IUP_COCOA_TABLE_DELEGATE_KEY = "IUP_COCOA_TABLE_DELEGATE_KEY";

static char kEditingRowKey;
static char kEditingColKey;
static char kEditEndedKey;
static char kEditBeginCalledKey;
static char kEditTextKey;

/* ========================================================================= */
/* Data Structures                                                           */
/* ========================================================================= */

static NSString* const kIupTableRowPasteboardType = @"com.iup.table.row";

typedef struct _IcocoaTableColumnInfo {
  NSString* title;
  CGFloat width;
  NSTextAlignment alignment;
  BOOL sortable;
  BOOL resizable;
} IcocoaTableColumnInfo;

typedef struct _IcocoaTableData {
  NSMutableArray* data_array;
  NSMutableDictionary* column_info;
  NSMutableDictionary* cell_attributes;
  BOOL is_virtual_mode;                 /* Using VALUE_CB callback */
  BOOL editable;
  int sort_column;                      /* Currently sorted column (-1 = none) */
  BOOL sort_ascending;
  int current_row;                      /* Currently focused row (1-based, 0=none) */
  int current_col;                      /* Currently focused column (1-based, 0=none) */
  int previous_selected_row;            /* Previously selected row (0-based, -1=none) for redraw */
  int previous_focused_row;             /* Previously focused row (1-based, 0=none) for focus rectangle redraw */
  int previous_focused_col;             /* Previously focused column (1-based, 0=none) for focus rectangle redraw */
  Ihandle** autosize_ticket;            /* The queued auto-size block's view of the table; NULL when none is queued */
} IcocoaTableData;

#define ICOCOA_TABLE_DATA(ih) ((IcocoaTableData*)((ih)->data->native_data))
#define COCOA_TABLE_AUTOSIZE_ROWS 100

/* ========================================================================= */
/* Custom NSTableCellView with Focus Rectangle                              */
/* ========================================================================= */

#ifdef GNUSTEP
@class IupCocoaTableFocusView;
#endif

@interface IupCocoaTableCellView : NSTableCellView
{
  BOOL isFocusedCell;
  Ihandle* ih;
#ifdef GNUSTEP
  IupCocoaTableFocusView* focusView;
#endif
}
@property (nonatomic, assign) BOOL isFocusedCell;
@property (nonatomic, assign) Ihandle* ih;
@property (nonatomic, retain) NSColor* customBackgroundColor;
@end

static void cocoaTableDrawFocusRect(IupCocoaTableCellView* cellView, NSRect bounds)
{
  Ihandle* ih = cellView.ih;
  if (!cellView.isFocusedCell || !ih || !iupAttribGetBoolean(ih, "FOCUSFEEDBACK"))
    return;

  NSView* rowView = [cellView superview];
  NSTableView* tableView = rowView ? (NSTableView*)[rowView superview] : nil;
  if (!tableView || ![tableView isKindOfClass:[NSTableView class]])
    return;

  NSResponder* firstResp = [[cellView window] firstResponder];
  BOOL tableHasFocus = NO;
  if ([firstResp isEqual:tableView])
    tableHasFocus = YES;
  else if ([firstResp isKindOfClass:[NSView class]] && [(NSView*)firstResp isDescendantOf:tableView])
    tableHasFocus = YES;
  else if ([firstResp isKindOfClass:[NSText class]])
  {
    id textDelegate = [(NSText*)firstResp delegate];
    if (textDelegate && [textDelegate isKindOfClass:[NSView class]] && [(NSView*)textDelegate isDescendantOf:tableView])
      tableHasFocus = YES;
  }

  if (!tableHasFocus)
    return;

  NSBezierPath* path = [NSBezierPath bezierPathWithRect:NSInsetRect(bounds, 1.5, 1.5)];
  CGFloat dashPattern[] = {2.0, 2.0};
  [path setLineDash:dashPattern count:2 phase:0.0];
  [path setLineWidth:1.0];
  [[NSColor labelColor] setStroke];
  [path stroke];
}

#ifdef GNUSTEP
/* GNUstep's cell text field paints over its superview, so the focus rectangle is drawn above it */
@interface IupCocoaTableFocusView : NSView
@property (nonatomic, assign) IupCocoaTableCellView* cellView;
@end

@implementation IupCocoaTableFocusView
@synthesize cellView;

- (BOOL)isOpaque { return NO; }
- (NSView*)hitTest:(NSPoint)point { (void)point; return nil; }

- (void)drawRect:(NSRect)dirtyRect
{
  (void)dirtyRect;
  if (cellView)
    cocoaTableDrawFocusRect(cellView, [self bounds]);
}
@end
#endif

static CGFloat cocoaTableTextFieldHeight(NSTextField* textField)
{
  static NSFont* cached_font = nil;
  static CGFloat cached_height = 0;
  NSFont* font = [textField font];
  NSString* text = [textField stringValue];
  BOOL single_line = [text rangeOfCharacterFromSet:[NSCharacterSet newlineCharacterSet]].location == NSNotFound;
  CGFloat height;

  if (single_line && font && font == cached_font)
    return cached_height;

  height = [textField intrinsicContentSize].height;

  if (single_line && font)
  {
    [cached_font release];
    cached_font = [font retain];
    cached_height = height;
  }

  return height;
}

@implementation IupCocoaTableCellView

@synthesize isFocusedCell;
@synthesize ih;
@synthesize customBackgroundColor;

- (void)dealloc
{
#ifdef GNUSTEP
  [focusView setCellView:nil];
#endif
  [customBackgroundColor release];
  [super dealloc];
}

- (void)layout
{
  [super layout];

  CGFloat cellWidth = self.bounds.size.width;

  NSTableView* tableView = (NSTableView*)[self superview];
  if (tableView && [tableView isKindOfClass:[NSTableView class]])
  {
    NSInteger row = [tableView rowForView:self];
    NSInteger column = [tableView columnForView:self];
    if (row >= 0 && column >= 0)
    {
      NSRect cellFrame = [tableView frameOfCellAtColumn:column row:row];
      cellWidth = cellFrame.size.width;
    }
  }

  CGFloat cellHeight = self.bounds.size.height;
  CGFloat xStart = 2.0;

  if (self.imageView && ![self.imageView isHidden])
  {
    NSSize imgSize = NSMakeSize(16.0, 16.0);
    if ([self.imageView imageScaling] == NSImageScaleNone && [self.imageView image])
      imgSize = [[self.imageView image] size];
    CGFloat imgY = floor((cellHeight - imgSize.height) / 2.0);
    [self.imageView setFrame:NSMakeRect(xStart, imgY, imgSize.width, imgSize.height)];
    xStart += imgSize.width + 4.0;
  }

  if (self.textField)
  {
    CGFloat textHeight = cocoaTableTextFieldHeight(self.textField);
#ifdef GNUSTEP
    /* GNUstep NSTextField inherits NSView's (-1,-1) intrinsicContentSize; fill the cell. */
    if (textHeight <= 0 || textHeight > cellHeight) textHeight = cellHeight;
#endif
    CGFloat yOffset = floor((cellHeight - textHeight) / 2.0);

    BOOL hasImage = (self.imageView && ![self.imageView isHidden]);
    NSTextAlignment alignment = [self.textField alignment];
    NSRect textFrame;

    if (!hasImage && alignment == NSTextAlignmentCenter)
    {
      CGFloat tw = cellWidth; if (tw < 0) tw = 0;
      textFrame = NSMakeRect(0.0, yOffset, tw, textHeight);
    }
    else
    {
      CGFloat tw = cellWidth - xStart - 4.0; if (tw < 0) tw = 0;
      textFrame = NSMakeRect(xStart, yOffset, tw, textHeight);
    }

    [self.textField setFrame:textFrame];
  }

#ifdef GNUSTEP
  if (!focusView)
  {
    focusView = [[IupCocoaTableFocusView alloc] initWithFrame:[self bounds]];
    [focusView setCellView:self];
    [self addSubview:focusView];
    [focusView release];
  }
  else if ([[self subviews] lastObject] != focusView)
  {
    [focusView retain];
    [focusView removeFromSuperview];
    [self addSubview:focusView];
    [focusView release];
  }
  [focusView setFrame:[self bounds]];
#endif
}

#ifdef GNUSTEP
/* NSView -layout never fires without Auto Layout; drive it from setFrame. */
- (void) setFrame:(NSRect)frame
{
  frame = iupcocoaClampRect(frame);
  if ([[self superview] isKindOfClass:[NSTableRowView class]])
    frame.origin.y = 0;
  [super setFrame:frame];
  [self layout];
}
#endif

- (void)drawRect:(NSRect)dirtyRect
{
#ifdef GNUSTEP
  iupcocoaGnustepFillCellRect(self, dirtyRect, self.customBackgroundColor);
#else
  if (self.customBackgroundColor)
  {
    /* clipsToBounds is NO, so filling dirtyRect would paint over the neighbouring cells */
    [self.customBackgroundColor setFill];
    NSRectFill(NSIntersectionRect(dirtyRect, [self bounds]));
  }
#endif
  [super drawRect:dirtyRect];

#ifndef GNUSTEP
  cocoaTableDrawFocusRect(self, [self bounds]);
#endif
}

@end

/* ========================================================================= */
/* Custom NSTableHeaderCell for proper sort indicator handling               */
/* ========================================================================= */

@interface IupCocoaTableHeaderCell : NSTableHeaderCell
@end

@implementation IupCocoaTableHeaderCell

- (void)drawInteriorWithFrame:(NSRect)cellFrame inView:(NSView*)controlView
{
  BOOL is_sorted = NO;
  BOOL ascending = YES;

  if ([controlView isKindOfClass:[NSTableHeaderView class]])
  {
    NSTableView* tableView = [(NSTableHeaderView*)controlView tableView];
    NSArray* descriptors = [tableView sortDescriptors];
    if ([descriptors count] > 0)
    {
      NSSortDescriptor* descriptor = [descriptors objectAtIndex:0];
      NSString* sortKey = [descriptor key];

      NSArray* columns = [tableView tableColumns];
      for (NSTableColumn* col in columns)
      {
        if ([col headerCell] == self && [[col identifier] isEqualToString:sortKey])
        {
          is_sorted = YES;
          ascending = [descriptor ascending];
          break;
        }
      }
    }
  }

  CGFloat arrow_space = 0;
  if (is_sorted)
  {
    NSRect sortRect = [self sortIndicatorRectForBounds:cellFrame];
    arrow_space = sortRect.size.width;
  }

  NSRect titleRect = cellFrame;
  titleRect.origin.x += 4.0;
  titleRect.size.width -= 8.0 + arrow_space;
  if (titleRect.size.width < 0)
    titleRect.size.width = 0;

  NSMutableParagraphStyle* style = [[NSMutableParagraphStyle alloc] init];
  [style setLineBreakMode:NSLineBreakByTruncatingTail];
  [style setAlignment:[self alignment]];

  NSDictionary* attrs = @{
    NSFontAttributeName: [self font],
    NSParagraphStyleAttributeName: style,
    NSForegroundColorAttributeName: [NSColor headerTextColor]
  };
  [style release];

  [[self stringValue] drawInRect:titleRect withAttributes:attrs];

  if (is_sorted)
    [self drawSortIndicatorWithFrame:cellFrame inView:controlView ascending:ascending priority:0];
}

@end

/* ========================================================================= */
/* Helper Functions                                                          */
/* ========================================================================= */

static NSTableView* cocoaTableGetTableView(Ihandle* ih)
{
  NSTableView* table_view = (NSTableView*)iupAttribGet(ih, "_IUPCOCOA_TABLEVIEW");
  return table_view;
}

static NSScrollView* cocoaTableGetScrollView(Ihandle* ih)
{
  return (NSScrollView*)ih->handle;
}

static IcocoaTableData* cocoaTableGetData(Ihandle* ih)
{
  return ICOCOA_TABLE_DATA(ih);
}

static void cocoaTableInitializeData(Ihandle* ih)
{
  IcocoaTableData* table_data = calloc(1, sizeof(IcocoaTableData));

  table_data->data_array = [[NSMutableArray alloc] init];
  table_data->column_info = [[NSMutableDictionary alloc] init];
  table_data->cell_attributes = [[NSMutableDictionary alloc] init];
  table_data->is_virtual_mode = NO;
  table_data->editable = NO;
  table_data->sort_column = -1;
  table_data->sort_ascending = YES;
  table_data->current_row = 0;
  table_data->current_col = 0;
  table_data->previous_selected_row = -1;
  table_data->previous_focused_row = 0;
  table_data->previous_focused_col = 0;

  ih->data->native_data = table_data;
}

static void cocoaTableFreeData(Ihandle* ih)
{
  IcocoaTableData* table_data = cocoaTableGetData(ih);
  if (table_data)
  {
    [table_data->data_array release];
    [table_data->column_info release];
    [table_data->cell_attributes release];
    /* A queued auto-size block outlives the data: it finds no table and frees the ticket. */
    if (table_data->autosize_ticket)
      *table_data->autosize_ticket = NULL;
    free(table_data);
    ih->data->native_data = NULL;
  }
}

static NSString* cocoaTableGetCellValue(Ihandle* ih, int lin, int col);

static BOOL cocoaTableIsCellEditable(Ihandle* ih, int col_1based)
{
  char name[50];
  snprintf(name, sizeof(name), "EDITABLE%d", col_1based);
  char* editable_str = iupAttribGet(ih, name);
  if (!editable_str)
    editable_str = iupAttribGet(ih, "EDITABLE");
  return iupStrBoolean(editable_str);
}

static void cocoaTableReloadFocusedCell(NSTableView* tableView, IcocoaTableData* table_data)
{
  if (table_data && table_data->current_row > 0 && table_data->current_col > 0)
  {
    NSInteger row_0based = table_data->current_row - 1;
    NSInteger col_0based = table_data->current_col - 1;

    if (row_0based >= 0 && row_0based < [tableView numberOfRows] &&
        col_0based >= 0 && col_0based < [tableView numberOfColumns])
    {
      NSIndexSet* rowIndexes = [NSIndexSet indexSetWithIndex:row_0based];
      NSIndexSet* colIndexes = [NSIndexSet indexSetWithIndex:col_0based];
      [tableView reloadDataForRowIndexes:rowIndexes columnIndexes:colIndexes];
    }
  }
}

static int cocoaTableValueChanged(const char* old_value, const char* new_value)
{
  if (!old_value && new_value && *new_value)
    return 1;
  if (old_value && !new_value)
    return 1;
  if (old_value && new_value && strcmp(old_value, new_value) != 0)
    return 1;
  return 0;
}

static NSImage* cocoaTableGetCellImage(Ihandle* ih, int lin, int col)
{
  IcocoaTableData* table_data = cocoaTableGetData(ih);
  char* image_name;

  if (!ih->data->show_image)
    return nil;

  if (table_data->is_virtual_mode)
    image_name = iupTableGetCellImageCb(ih, lin, col);
  else
    image_name = iupAttribGetId2(ih, "_IUPCOCOA_CELLIMAGE", lin, col);

  return image_name ? (NSImage*)iupImageGetImage(image_name, ih, 0, NULL) : nil;
}

static void cocoaTableFitRowToImage(Ihandle* ih, NSImage* image)
{
  NSTableView* tableView = cocoaTableGetTableView(ih);
  CGFloat height;

  if (ih->data->fit_image || !image || !tableView)
    return;

  height = [image size].height + 4.0;
  if (height > [tableView rowHeight])
    [tableView setRowHeight:height];
}

static CGFloat cocoaTableCalculateColumnWidth(Ihandle* ih, int col_index, NSFont* font)
{
  CGFloat max_width = 0.0;
  int max_rows_to_check = (ih->data->num_lin > COCOA_TABLE_AUTOSIZE_ROWS) ? COCOA_TABLE_AUTOSIZE_ROWS : ih->data->num_lin;

  NSTableView* tableView = cocoaTableGetTableView(ih);
  if (tableView)
  {
    NSArray* columns = [tableView tableColumns];
    if (col_index < [columns count])
    {
      NSTableColumn* column = [columns objectAtIndex:col_index];
      NSString* title = [column.headerCell stringValue];
      if (title && [title length] > 0)
      {
        NSDictionary* attrs = @{NSFontAttributeName: font};
        NSSize title_size = [title sizeWithAttributes:attrs];
        CGFloat title_width = title_size.width + 8.0;
        if (ih->data->sortable)
          title_width += 12.0;
        if (title_width > max_width)
          max_width = title_width;
      }
    }
  }

  for (int lin = 0; lin < max_rows_to_check; lin++)
  {
    CGFloat cell_width = 16.0;
    NSString* cell_value = cocoaTableGetCellValue(ih, lin, col_index);
    NSImage* image = cocoaTableGetCellImage(ih, lin + 1, col_index + 1);

    if (cell_value && [cell_value length] > 0)
    {
      NSDictionary* attrs = @{NSFontAttributeName: font};
      cell_width += [cell_value sizeWithAttributes:attrs].width;
    }

    if (image)
      cell_width += (ih->data->fit_image ? 16.0 : [image size].width) + 4.0;

    if (cell_width > max_width)
      max_width = cell_width;
  }

  return max_width;
}

static NSString* cocoaTableGetCellValue(Ihandle* ih, int lin, int col)
{
  IcocoaTableData* table_data = cocoaTableGetData(ih);

  if (table_data->is_virtual_mode)
  {
    if (IupGetCallback(ih, "VALUE_CB"))
    {
      char* value = iupTableGetCellValueCb(ih, lin + 1, col + 1);
      if (value)
        return iupcocoaStrToNSString(value);
      return @"";
    }
  }

  if (lin >= 0 && lin < [table_data->data_array count])
  {
    NSMutableArray* row = [table_data->data_array objectAtIndex:lin];
    if (col >= 0 && col < [row count])
    {
      id obj = [row objectAtIndex:col];
      if ([obj isKindOfClass:[NSString class]])
        return (NSString*)obj;
    }
  }

  return @"";
}

static void cocoaTableSetCellValue(Ihandle* ih, int lin, int col, const char* value)
{
  IcocoaTableData* table_data = cocoaTableGetData(ih);

  while (lin >= [table_data->data_array count])
  {
    NSMutableArray* row = [[NSMutableArray alloc] init];
    [table_data->data_array addObject:row];
    [row release];
  }

  NSMutableArray* row = [table_data->data_array objectAtIndex:lin];

  while (col >= [row count])
  {
    [row addObject:@""];
  }

  NSString* str = value ? iupcocoaStrToNSString(value) : @"";
  [row replaceObjectAtIndex:col withObject:str];
}

static BOOL cocoaTableUsesSystemRowColors(Ihandle* ih)
{
#ifdef GNUSTEP
  (void)ih;
  return NO;
#else
  return iupAttribGetBoolean(ih, "ALTERNATEROWS") &&
         !iupAttribGet(ih, "EVENROWCOLOR") && !iupAttribGet(ih, "ODDROWCOLOR");
#endif
}

static void cocoaTableUpdateAlternatingRows(Ihandle* ih, NSTableView* tableView)
{
  [tableView setUsesAlternatingRowBackgroundColors:cocoaTableUsesSystemRowColors(ih)];
}

static NSColor* cocoaTableGetRowBackgroundColor(Ihandle* ih, int row)
{
  /* row is 0-based NSTableView row index, lin is 1-based IUP index */
  int lin = row + 1;

  char* bgcolor = iupAttribGetId2(ih, "BGCOLOR", lin, 0);

  if (!bgcolor && !cocoaTableUsesSystemRowColors(ih) && iupAttribGetBoolean(ih, "ALTERNATEROWS"))
  {
    bgcolor = iupTableGetAlternateColor(ih, lin);
    if (!bgcolor)
      bgcolor = iupAttribGetStr(ih, "BGCOLOR");
  }

  if (bgcolor && *bgcolor)
  {
    unsigned char r, g, b;
    if (iupStrToRGB(bgcolor, &r, &g, &b))
    {
      return [NSColor colorWithSRGBRed:r/255.0 green:g/255.0 blue:b/255.0 alpha:1.0];
    }
  }

  return nil;
}

static void cocoaTableApplyCellColors(Ihandle* ih, NSTableCellView* cellView, int lin, int col, BOOL isSelected)
{
  /* lin and col are 1-based IUP indices */
  NSTextField* textField = cellView.textField;

  IupCocoaTableCellView* iupCellView = (IupCocoaTableCellView*)cellView;
  int cells_selected = iupTableCellsIsSelected(ih, lin, col);
  if (cells_selected)
    isSelected = NO;

  if (!isSelected)
  {
    char* bgcolor = cells_selected ? iupTableCellsBgColor() : NULL;
    if (!bgcolor)
      bgcolor = iupTableGetCellBgColor(ih, lin, col);

    if (bgcolor && *bgcolor)
    {
      unsigned char r, g, b;
      if (iupStrToRGB(bgcolor, &r, &g, &b))
      {
        iupCellView.customBackgroundColor = [NSColor colorWithSRGBRed:r/255.0 green:g/255.0 blue:b/255.0 alpha:1.0];
      }
    }
    else
    {
#ifdef GNUSTEP
      /* GNUstep never calls NSTableRowView -drawBackgroundInRect:, the cells carry the line color */
      iupCellView.customBackgroundColor = cocoaTableGetRowBackgroundColor(ih, lin - 1);
#else
      iupCellView.customBackgroundColor = nil;
#endif
    }
  }
  else
  {
    iupCellView.customBackgroundColor = nil;
  }
  [iupCellView setNeedsDisplay:YES];

  /* Foreground color - hierarchy: L:C > :C > L:0 */
  char* fgcolor = cells_selected ? iupTableCellsFgColor() : NULL;
  if (!fgcolor)
    fgcolor = iupTableGetCellFgColor(ih, lin, col);

  if (fgcolor && *fgcolor)
  {
    unsigned char r, g, b;
    if (iupStrToRGB(fgcolor, &r, &g, &b))
    {
      NSColor* color = [NSColor colorWithSRGBRed:r/255.0 green:g/255.0 blue:b/255.0 alpha:1.0];
      [textField setTextColor:color];
    }
  }
  else
  {
    [textField setTextColor:[NSColor controlTextColor]];
  }
}

/* Apply cell font - hierarchy: L:C > 0:C > L:0 */
static void cocoaTableApplyCellFont(Ihandle* ih, NSTextField* textField, int lin, int col)
{
  char* font = iupAttribGetId2(ih, "FONT", lin, col);
  if (!font)
    font = iupAttribGetId2(ih, "FONT", 0, col);
  if (!font)
    font = iupAttribGetId2(ih, "FONT", lin, 0);

  if (font && *font)
  {
    IupCocoaFont* iup_font = iupcocoaFindFont(font);
    if (iup_font)
    {
      NSFont* ns_font = [iup_font nativeFont];
      if (ns_font)
        [textField setFont:ns_font];
    }
  }
  else
  {
    char* default_font = iupAttribGetStr(ih, "FONT");
    if (default_font && *default_font)
    {
      IupCocoaFont* iup_font = iupcocoaFindFont(default_font);
      if (iup_font)
      {
        NSFont* ns_font = [iup_font nativeFont];
        if (ns_font)
          [textField setFont:ns_font];
      }
    }
    else
    {
      [textField setFont:[NSFont systemFontOfSize:[NSFont systemFontSize]]];
    }
  }
}

/* ========================================================================= */
/* Custom Table Header View                                                  */
/* ========================================================================= */

@interface IupNarrowTableHeaderView : NSTableHeaderView
@end

@implementation IupNarrowTableHeaderView

#ifdef GNUSTEP
/* GNUstep moves the column during the drag and never sends tableView:didDragTableColumn: */
- (void)mouseDown:(NSEvent*)event
{
  NSTableView* tableView = [self tableView];
  NSTableColumn* moved = nil;
  NSInteger distance = 0;
  NSArray* columns;

  [super mouseDown:event];

  columns = [tableView tableColumns];
  for (NSInteger i = 0; i < (NSInteger)[columns count]; i++)
  {
    NSTableColumn* column = [columns objectAtIndex:i];
    NSNumber* stored = objc_getAssociatedObject(column, "iup_col");
    NSInteger d = stored ? labs((long)([stored integerValue] - 1 - i)) : 0;
    if (d > distance)
    {
      distance = d;
      moved = column;
    }
  }

  if (moved && [[tableView delegate] respondsToSelector:@selector(tableView:didDragTableColumn:)])
    [(id)[tableView delegate] tableView:tableView didDragTableColumn:moved];
}
#endif

- (NSRect)headerRectOfColumn:(NSInteger)column
{
  NSRect rect = [super headerRectOfColumn:column];
  NSTableView* tableView = [self tableView];

  if (!tableView)
    return rect;

  NSInteger numColumns = [tableView numberOfColumns];

  if (column == numColumns - 1)
  {
    Ihandle* ih = (Ihandle*)objc_getAssociatedObject(tableView, "_IUPCOCOA_IHANDLE");
    if (ih)
    {
      const char* last_col_width_set = iupAttribGet(ih, "_IUP_TABLE_LAST_COL_WIDTH_SET");
      if ((last_col_width_set && iupStrBoolean(last_col_width_set)) || !ih->data->stretch_last)
      {
        return rect;
      }
    }

    CGFloat headerWidth = NSWidth([self bounds]);
    CGFloat rectMaxX = NSMaxX(rect);

    if (rectMaxX < headerWidth)
    {
      rect.size.width += (headerWidth - rectMaxX);
    }
  }

  return rect;
}

@end

/* ========================================================================= */
/* Custom Table View                                                        */
/* ========================================================================= */

static void cocoaTableBeginEdit(NSTableView* tableView, NSInteger col, NSInteger row, NSEvent* event)
{
#ifdef GNUSTEP
  NSTableCellView* cellView = (NSTableCellView*)[tableView viewAtColumn:col row:row makeIfNecessary:NO];
  [cellView.textField setEditable:YES];
  [[tableView window] makeFirstResponder:cellView.textField];
  (void)event;
#else
  [tableView editColumn:col row:row withEvent:event select:YES];
#endif
}

@interface IupCocoaTableView : NSTableView
{
  Ihandle* ih;
  BOOL cells_tracking;
  BOOL click_ignored;
}
- (id)initWithIhandle:(Ihandle*)ihandle;
@end

@implementation IupCocoaTableView

- (id)initWithIhandle:(Ihandle*)ihandle
{
  self = [super initWithFrame:NSZeroRect];
  if (self)
  {
    ih = ihandle;
  }
  return self;
}

#ifdef GNUSTEP
- (NSDragOperation)draggingSourceOperationMaskForLocal:(BOOL)is_local
{
  if (!is_local)
    return NSDragOperationCopy;

  if (ih->data->show_dragdrop)
    return NSDragOperationMove | NSDragOperationCopy;

  return iupAttribGetBoolean(ih, "DRAGSOURCEMOVE") ? (NSDragOperationMove | NSDragOperationCopy) : NSDragOperationCopy;
}

- (void)draggedImage:(NSImage*)dragged_image endedAt:(NSPoint)screen_point operation:(NSDragOperation)drag_operation
{
  if (!ih->data->show_dragdrop)
    cocoaSourceDragAppEnded(ih, drag_operation);
}
#endif

- (void)trackPressAtPoint:(NSPoint)point
{
  NSInteger clickedCol = [self columnAtPoint:point];
  NSInteger clickedRow = [self rowAtPoint:point];

  IcocoaTableData* table_data = ICOCOA_TABLE_DATA(ih);
  int old_focused_col = 0;
  int old_focused_row = 0;
  if (table_data)
  {
    old_focused_col = table_data->current_col;
    old_focused_row = table_data->current_row;
  }

  if (table_data)
  {
    table_data->current_col = (clickedCol >= 0) ? (int)(clickedCol + 1) : 1;
    table_data->current_row = (clickedRow >= 0) ? (int)(clickedRow + 1) : 0;
  }

  if (table_data && old_focused_row == table_data->current_row && old_focused_col != table_data->current_col)
  {
    if (old_focused_row > 0)
    {
      NSMutableIndexSet* colsToReload = [NSMutableIndexSet indexSet];
      if (old_focused_col > 0)
        [colsToReload addIndex:(old_focused_col - 1)];
      if (table_data->current_col > 0)
        [colsToReload addIndex:(table_data->current_col - 1)];

      if ([colsToReload count] > 0)
      {
        NSIndexSet* rowSet = [NSIndexSet indexSetWithIndex:(old_focused_row - 1)];
        [self reloadDataForRowIndexes:rowSet columnIndexes:colsToReload];
      }
    }

    IFnii enteritem_cb = (IFnii)IupGetCallback(ih, "ENTERITEM_CB");
    if (enteritem_cb)
    {
      enteritem_cb(ih, table_data->current_row, table_data->current_col);
    }
  }
}

- (void)cellsFocusLin:(int)lin col:(int)col
{
  IcocoaTableData* table_data = ICOCOA_TABLE_DATA(ih);
  int old_row = table_data->current_row;
  int old_col = table_data->current_col;

  if (lin < 1 || lin > ih->data->num_lin || col < 1 || col > ih->data->num_col)
    return;

  table_data->current_row = lin;
  table_data->current_col = col;
  [self scrollRowToVisible:lin - 1];
  [self scrollColumnToVisible:col - 1];
  iupTableCellsCollapse(ih);

  if (old_row != lin || old_col != col)
  {
    IFnii enteritem_cb = (IFnii)IupGetCallback(ih, "ENTERITEM_CB");
    if (enteritem_cb)
      enteritem_cb(ih, lin, col);
  }
}

- (BOOL)callClickCb:(NSEvent*)event atPoint:(NSPoint)point
{
  NSInteger clickedCol = [self columnAtPoint:point];
  NSInteger clickedRow = [self rowAtPoint:point];
  IFniis click_cb = (IFniis)IupGetCallback(ih, "CLICK_CB");

  click_ignored = NO;
  if (!click_cb || clickedRow < 0 || clickedCol < 0)
    return NO;

  char status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;
  iupcocoaButtonKeySetStatus(event, status);

  int ret = click_cb(ih, (int)clickedRow + 1, (int)clickedCol + 1, status);
  if (!iupObjectCheck(ih))
    click_ignored = YES;
  else if (ret == IUP_CLOSE)
    IupExitLoop();
  else if (ret == IUP_IGNORE)
    click_ignored = YES;
  return click_ignored;
}

- (void)mouseDown:(NSEvent*)event
{
  NSPoint point = [self convertPoint:[event locationInWindow] fromView:nil];

  if ([self callClickCb:event atPoint:point])
    return;

  if (iupTableCellsMode(ih))
  {
    NSInteger clickedCol = [self columnAtPoint:point];
    NSInteger clickedRow = [self rowAtPoint:point];

    if (clickedRow < 0 || clickedCol < 0)
    {
      [super mouseDown:event];
      return;
    }

    [[self window] makeFirstResponder:self];

    if ([event modifierFlags] & NSEventModifierFlagShift)
    {
      iupTableCellsExtendTo(ih, (int)clickedRow + 1, (int)clickedCol + 1);
      return;
    }

    [self cellsFocusLin:(int)clickedRow + 1 col:(int)clickedCol + 1];

    cells_tracking = YES;
    return;
  }

#ifdef GNUSTEP
  [[self window] makeFirstResponder:self];
#endif
  [self trackPressAtPoint:point];
  [super mouseDown:event];
}

- (void)mouseDragged:(NSEvent*)event
{
  if (click_ignored)
    return;

  if (!cells_tracking)
  {
    [super mouseDragged:event];
    return;
  }

  NSPoint point = [self convertPoint:[event locationInWindow] fromView:nil];
  NSInteger col = [self columnAtPoint:point];
  NSInteger row = [self rowAtPoint:point];
  if (row >= 0 && col >= 0)
    iupTableCellsExtendTo(ih, (int)row + 1, (int)col + 1);
}

- (void)mouseUp:(NSEvent*)event
{
  if (click_ignored)
    return;

  if (!cells_tracking)
  {
    [super mouseUp:event];
    return;
  }

  cells_tracking = NO;
}

- (void)rightMouseDown:(NSEvent*)event
{
  NSPoint point = [self convertPoint:[event locationInWindow] fromView:nil];
  NSInteger clickedCol = [self columnAtPoint:point];
  NSInteger clickedRow = [self rowAtPoint:point];

  if ([self callClickCb:event atPoint:point])
    return;

  if (clickedRow >= 0 && clickedCol >= 0)
  {
    if (iupTableCellsMode(ih))
    {
      [[self window] makeFirstResponder:self];
      iupAttribSet(ih, "_IUPTABLE_CELLS_KEEP", "1");
      [self cellsFocusLin:(int)clickedRow + 1 col:(int)clickedCol + 1];
      iupAttribSet(ih, "_IUPTABLE_CELLS_KEEP", NULL);
    }
    else
    {
      IcocoaTableData* table_data = ICOCOA_TABLE_DATA(ih);
      int old_row = table_data ? table_data->current_row : 0;
      BOOL keep = iupTableRightClickKeepsSelection(ih, (int)clickedRow + 1);

      [self trackPressAtPoint:point];
      if (!keep && !iupStrEqualNoCase(iupAttribGetStr(ih, "SELECTIONMODE"), "NONE"))
        [self selectRowIndexes:[NSIndexSet indexSetWithIndex:clickedRow] byExtendingSelection:NO];

      if (table_data && old_row != table_data->current_row)
      {
        NSMutableIndexSet* rows = [NSMutableIndexSet indexSetWithIndex:clickedRow];
        if (old_row > 0 && old_row <= [self numberOfRows])
          [rows addIndex:old_row - 1];
        [self reloadDataForRowIndexes:rows columnIndexes:[NSIndexSet indexSetWithIndexesInRange:NSMakeRange(0, [self numberOfColumns])]];

        IFnii enteritem_cb = (IFnii)IupGetCallback(ih, "ENTERITEM_CB");
        if (keep && enteritem_cb)
          enteritem_cb(ih, table_data->current_row, table_data->current_col);
      }
    }

    IFnii cb = (IFnii)IupGetCallback(ih, "RIGHTCLICK_CB");
    if (cb)
      cb(ih, (int)clickedRow + 1, (int)clickedCol + 1);
  }

  [super rightMouseDown:event];
}

- (NSRect)frameOfCellAtColumn:(NSInteger)column row:(NSInteger)row
{
  NSRect rect = [super frameOfCellAtColumn:column row:row];

  NSInteger numColumns = [self numberOfColumns];

  if (column == numColumns - 1)
  {
    Ihandle* table_ih = (Ihandle*)objc_getAssociatedObject(self, "_IUPCOCOA_IHANDLE");
    if (table_ih)
    {
      const char* last_col_width_set = iupAttribGet(table_ih, "_IUP_TABLE_LAST_COL_WIDTH_SET");
      if ((last_col_width_set && iupStrBoolean(last_col_width_set)) || !table_ih->data->stretch_last)
      {
        return rect;
      }
    }

    NSScrollView* scrollView = [self enclosingScrollView];
    CGFloat tableWidth = scrollView ? NSWidth(scrollView.documentVisibleRect) : NSWidth([self visibleRect]);
    CGFloat rectMaxX = NSMaxX(rect);

    if (rectMaxX < tableWidth)
    {
      rect.size.width += (tableWidth - rectMaxX);
    }
  }

  return rect;
}

- (BOOL)performKeyEquivalent:(NSEvent*)event
{
  NSString* chars = [event charactersIgnoringModifiers];
  if ([chars length] == 0)
    return [super performKeyEquivalent:event];

  unichar ch = [chars characterAtIndex:0];
  NSUInteger modifiers = [event modifierFlags];

  if ((modifiers & NSEventModifierFlagCommand) && (ch == 'c' || ch == 'C'))
  {
    int focus_lin, focus_col;
    iupdrvTableGetFocusCell(ih, &focus_lin, &focus_col);
    NSInteger selectedRow = focus_lin - 1;
    int selectedColumn = focus_col - 1;

    if (selectedRow >= 0 && selectedColumn >= 0)
    {
      NSString* value = cocoaTableGetCellValue(ih, (int)selectedRow, selectedColumn);
      NSPasteboard* pasteboard = [NSPasteboard generalPasteboard];
      [pasteboard clearContents];
      [pasteboard setString:value forType:NSPasteboardTypeString];
    }
    return YES;
  }

  if ((modifiers & NSEventModifierFlagCommand) && (ch == 'v' || ch == 'V'))
  {
    int focus_lin, focus_col;
    iupdrvTableGetFocusCell(ih, &focus_lin, &focus_col);
    NSInteger selectedRow = focus_lin - 1;
    int selectedColumn = focus_col - 1;

    if (selectedRow >= 0 && selectedColumn >= 0)
    {
      int col_1based = selectedColumn + 1;
      if (cocoaTableIsCellEditable(ih, col_1based))
      {
        NSPasteboard* pasteboard = [NSPasteboard generalPasteboard];
        NSString* text = [pasteboard stringForType:NSPasteboardTypeString];
        if (text)
        {
          const char* new_value = [text UTF8String];

          char* old_value_ptr = iupdrvTableGetCellValue(ih, (int)selectedRow + 1, col_1based);
          char* old_value = old_value_ptr ? iupStrDup(old_value_ptr) : NULL;

          cocoaTableSetCellValue(ih, (int)selectedRow, selectedColumn, new_value);

          NSIndexSet* rowSet = [NSIndexSet indexSetWithIndex:selectedRow];
          NSIndexSet* colSet = [NSIndexSet indexSetWithIndex:selectedColumn];
          [self reloadDataForRowIndexes:rowSet columnIndexes:colSet];

          if (cocoaTableValueChanged(old_value, new_value))
          {
            IFnii cb = (IFnii)IupGetCallback(ih, "VALUECHANGED_CB");
            if (cb)
              cb(ih, (int)selectedRow + 1, col_1based);
          }

          if (old_value)
            free(old_value);
        }
      }
    }
    return YES;
  }

  return [super performKeyEquivalent:event];
}

- (void)keyDown:(NSEvent*)event
{
  NSString* chars = [event charactersIgnoringModifiers];
  if ([chars length] == 0)
  {
    [super keyDown:event];
    return;
  }

  unichar ch = [chars characterAtIndex:0];
  IcocoaTableData* table_data = ICOCOA_TABLE_DATA(ih);

  if (ch == NSTabCharacter || ch == NSBackTabCharacter)
  {
    int mac_key_code = [event keyCode];
    if (!iupcocoaKeyEvent(ih, event, mac_key_code, true))
      [super keyDown:event];
    return;
  }

  if (ch == NSCarriageReturnCharacter || ch == NSEnterCharacter)
  {
    int focus_lin, col_1based;
    iupdrvTableGetFocusCell(ih, &focus_lin, &col_1based);
    NSInteger selectedRow = focus_lin - 1;
    NSInteger selectedColumn = col_1based - 1;

    if (selectedRow >= 0 && selectedColumn >= 0)
    {
      if (cocoaTableIsCellEditable(ih, col_1based))
      {
        NSTableColumn* column = [[self tableColumns] objectAtIndex:selectedColumn];
        if (column)
        {
          int lin = (int)selectedRow + 1;
          IFnii editbegin_cb = (IFnii)IupGetCallback(ih, "EDITBEGIN_CB");
          if (editbegin_cb)
          {
            int ret = editbegin_cb(ih, lin, col_1based);
            if (ret == IUP_IGNORE)
              return;
          }

          objc_setAssociatedObject(self, &kEditingRowKey, @(selectedRow), OBJC_ASSOCIATION_RETAIN);
          objc_setAssociatedObject(self, &kEditingColKey, @(selectedColumn), OBJC_ASSOCIATION_RETAIN);
          objc_setAssociatedObject(self, &kEditEndedKey, @(NO), OBJC_ASSOCIATION_RETAIN);
          objc_setAssociatedObject(self, &kEditBeginCalledKey, @(YES), OBJC_ASSOCIATION_RETAIN);

          cocoaTableBeginEdit(self, selectedColumn, selectedRow, event);
        }
      }
    }
    return;
  }

  if (table_data && iupTableCellsMode(ih))
  {
    NSEventModifierFlags mods = [event modifierFlags];
    int dlin = 0, dcol = 0;

    if (ch == NSUpArrowFunctionKey) dlin = -1;
    else if (ch == NSDownArrowFunctionKey) dlin = 1;
    else if (ch == NSLeftArrowFunctionKey) dcol = -1;
    else if (ch == NSRightArrowFunctionKey) dcol = 1;

    if ((dlin || dcol) && (mods & NSEventModifierFlagShift))
    {
      iupTableCellsExtendBy(ih, dlin, dcol);
      return;
    }
    if (dlin || dcol)
    {
      [self cellsFocusLin:table_data->current_row + dlin col:table_data->current_col + dcol];
      return;
    }
    if ((ch == 'a' || ch == 'A') && (mods & NSEventModifierFlagCommand))
    {
      iupTableCellsSelectAll(ih);
      return;
    }
  }

  if (table_data)
  {
    int num_cols = ih->data->num_col;
    BOOL col_changed = NO;
    int old_focused_col = table_data->current_col;
    NSInteger currentRow = [self selectedRow];

    if (ch == NSLeftArrowFunctionKey)
    {
      if (table_data->current_col > 1)
      {
        table_data->current_col--;
        col_changed = YES;
      }
    }
    else if (ch == NSRightArrowFunctionKey)
    {
      if (table_data->current_col < num_cols)
      {
        table_data->current_col++;
        col_changed = YES;
      }
    }

    if (col_changed && currentRow >= 0)
    {
      NSMutableIndexSet* colsToReload = [NSMutableIndexSet indexSet];
      if (old_focused_col > 0)
        [colsToReload addIndex:(old_focused_col - 1)];
      if (table_data->current_col > 0)
        [colsToReload addIndex:(table_data->current_col - 1)];

      if ([colsToReload count] > 0)
      {
        NSIndexSet* rowSet = [NSIndexSet indexSetWithIndex:currentRow];
        [self reloadDataForRowIndexes:rowSet columnIndexes:colsToReload];
      }

      IFnii enteritem_cb = (IFnii)IupGetCallback(ih, "ENTERITEM_CB");
      if (enteritem_cb)
      {
        enteritem_cb(ih, (int)currentRow + 1, table_data->current_col);
      }
      return;
    }
  }

  [super keyDown:event];
}

- (BOOL)becomeFirstResponder
{
  BOOL result = [super becomeFirstResponder];
  if (result)
  {
    cocoaTableReloadFocusedCell(self, ICOCOA_TABLE_DATA(ih));
    iupcocoaFocusIn(ih);
  }
  return result;
}

- (BOOL)resignFirstResponder
{
  cocoaTableReloadFocusedCell(self, ICOCOA_TABLE_DATA(ih));
  iupcocoaFocusOut(ih);
  return [super resignFirstResponder];
}

@end

/* ========================================================================= */
/* NSTableViewDataSource Protocol Implementation                             */
/* ========================================================================= */

static void cocoaTableUpdateResizingMasks(Ihandle* ih)
{
  NSTableView* tableView = cocoaTableGetTableView(ih);
  NSArray* columns = [tableView tableColumns];
  int count = (int)[columns count];
  int last_set = 0;

  for (int i = 0; i < count; i++)
  {
    NSTableColumn* column = [columns objectAtIndex:i];
    int explicit_width = iupAttribGetId(ih, "_IUP_TABLE_EXPWIDTH", i + 1) != NULL;
    NSUInteger mask = ih->data->user_resize ? NSTableColumnUserResizingMask : NSTableColumnNoResizing;

    if (i == count - 1)
    {
      last_set = explicit_width || !ih->data->stretch_last;
      if (!last_set)
        mask |= NSTableColumnAutoresizingMask;
    }

    [column setResizingMask:mask];
  }

  iupAttribSet(ih, "_IUP_TABLE_LAST_COL_WIDTH_SET", last_set ? "YES" : "NO");
}

static void cocoaTableMoveColumn(Ihandle* ih, NSTableView* tableView, int from_col, int to_col, int attribs)
{
  IcocoaTableData* table_data = cocoaTableGetData(ih);
  NSArray* columns = [tableView tableColumns];
  int num_col = (int)[columns count];
  NSMutableArray* widths = [NSMutableArray arrayWithCapacity:num_col];
  NSMutableDictionary* info = [NSMutableDictionary dictionary];
  NSArray* descriptors = [tableView sortDescriptors];
  NSIndexSet* selected = [[tableView selectedRowIndexes] copy];
  int c, lin, step = (from_col < to_col) ? 1 : -1;

  if (num_col > ih->data->num_col)
    num_col = ih->data->num_col;

  for (c = 0; c < num_col; c++)
  {
    NSTableColumn* column = [columns objectAtIndex:c];
    [widths addObject:[NSNumber numberWithDouble:[column width]]];
  }

  if (!table_data->is_virtual_mode)
  {
    for (NSMutableArray* row in table_data->data_array)
    {
      while ((int)[row count] < num_col)
        [row addObject:@""];
      id moved = [[row objectAtIndex:from_col - 1] retain];
      [row removeObjectAtIndex:from_col - 1];
      [row insertObject:moved atIndex:to_col - 1];
      [moved release];
    }
  }

  for (NSNumber* key in table_data->column_info)
    [info setObject:[table_data->column_info objectForKey:key] forKey:@(iupTableMoveColPos([key intValue] + 1, from_col, to_col) - 1)];
  [table_data->column_info removeAllObjects];
  [table_data->column_info addEntriesFromDictionary:info];

  for (lin = 1; lin <= ih->data->num_lin; lin++)
  {
    char* saved = iupStrDup(iupAttribGetId2(ih, "_IUPCOCOA_CELLIMAGE", lin, from_col));
    for (c = from_col; c != to_col; c += step)
      iupAttribSetStrId2(ih, "_IUPCOCOA_CELLIMAGE", lin, c, iupAttribGetId2(ih, "_IUPCOCOA_CELLIMAGE", lin, c + step));
    iupAttribSetStrId2(ih, "_IUPCOCOA_CELLIMAGE", lin, to_col, saved);
    if (saved) free(saved);
  }

  {
    char* saved = iupStrDup(iupAttribGetId(ih, "_IUP_TABLE_EXPWIDTH", from_col));
    for (c = from_col; c != to_col; c += step)
      iupAttribSetStrId(ih, "_IUP_TABLE_EXPWIDTH", c, iupAttribGetId(ih, "_IUP_TABLE_EXPWIDTH", c + step));
    iupAttribSetStrId(ih, "_IUP_TABLE_EXPWIDTH", to_col, saved);
    if (saved) free(saved);
  }

  {
    char* saved = iupStrDup(iupAttribGetId(ih, "_IUPCOCOA_COLTITLE", from_col));
    for (c = from_col; c != to_col; c += step)
      iupAttribSetStrId(ih, "_IUPCOCOA_COLTITLE", c, iupAttribGetId(ih, "_IUPCOCOA_COLTITLE", c + step));
    iupAttribSetStrId(ih, "_IUPCOCOA_COLTITLE", to_col, saved);
    if (saved) free(saved);
  }

  if (attribs)
    iupTableMoveColAttribs(ih, from_col, to_col);

  for (c = 0; c < num_col; c++)
  {
    NSTableColumn* column = [columns objectAtIndex:iupTableMoveColPos(c + 1, from_col, to_col) - 1];
    [column setWidth:[[widths objectAtIndex:c] doubleValue]];
  }

  for (c = 0; c < num_col; c++)
  {
    char* title = iupAttribGetId(ih, "_IUPCOCOA_COLTITLE", c + 1);
    [[[columns objectAtIndex:c] headerCell] setStringValue:title ? iupcocoaStrToNSString(title) : [NSString stringWithFormat:@"Col %d", c + 1]];
  }

  if ([descriptors count] > 0)
  {
    NSSortDescriptor* old = [descriptors objectAtIndex:0];
    int sort_col = [[old key] intValue] + 1;
    NSSortDescriptor* descriptor = [NSSortDescriptor sortDescriptorWithKey:[NSString stringWithFormat:@"%d", iupTableMoveColPos(sort_col, from_col, to_col) - 1]
                                                                ascending:[old ascending]];
    iupAttribSet(ih, "_IUPCOCOA_SORTBUSY", "1");
    [tableView setSortDescriptors:[NSArray arrayWithObject:descriptor]];
    iupAttribSet(ih, "_IUPCOCOA_SORTBUSY", NULL);
    [[tableView headerView] setNeedsDisplay:YES];
  }

  if (table_data->current_col > 0)
    table_data->current_col = iupTableMoveColPos(table_data->current_col, from_col, to_col);

  cocoaTableUpdateResizingMasks(ih);
  [tableView reloadData];

  if (![[tableView selectedRowIndexes] isEqualToIndexSet:selected])
  {
    iupAttribSet(ih, "_IUPTABLE_IGNORE_SELECTION_CB", "1");
    [tableView selectRowIndexes:selected byExtendingSelection:NO];
    iupAttribSet(ih, "_IUPTABLE_IGNORE_SELECTION_CB", NULL);
  }
  [selected release];
}

@interface IupCocoaTableDataSource : NSObject <NSTableViewDataSource>
{
  Ihandle* ih;
}
- (id)initWithIhandle:(Ihandle*)ihandle;
@end

@implementation IupCocoaTableDataSource

- (id)initWithIhandle:(Ihandle*)ihandle
{
  self = [super init];
  if (self)
  {
    ih = ihandle;
  }
  return self;
}

- (NSInteger)numberOfRowsInTableView:(NSTableView*)tableView
{
  return ih->data->num_lin;
}

- (id)tableView:(NSTableView*)tableView
    objectValueForTableColumn:(NSTableColumn*)tableColumn
    row:(NSInteger)row
{
  NSInteger col = [[tableColumn identifier] integerValue];
  return cocoaTableGetCellValue(ih, (int)row, (int)col);
}

- (id<NSPasteboardWriting>)tableView:(NSTableView*)tableView pasteboardWriterForRow:(NSInteger)row
{
  if (!ih->data->show_dragdrop)
  {
    /* AppKit asks for the payload before it moves the selection */
    if (![[tableView selectedRowIndexes] containsIndex:row])
      [tableView selectRowIndexes:[NSIndexSet indexSetWithIndex:row] byExtendingSelection:NO];

    NSRect row_rect = [tableView rectOfRow:row];
    return cocoaSourceDragAppPasteboardItem(ih, (int)NSMinX(row_rect), (int)NSMinY(row_rect));
  }
  NSPasteboardItem* item = [[[NSPasteboardItem alloc] init] autorelease];
  [item setString:[NSString stringWithFormat:@"%ld", (long)row] forType:kIupTableRowPasteboardType];
  return item;
}

#ifdef GNUSTEP
- (BOOL)tableView:(NSTableView*)tableView writeRowsWithIndexes:(NSIndexSet*)rows toPasteboard:(NSPasteboard*)pboard
{
  if (ih->data->show_dragdrop)
  {
    [pboard declareTypes:[NSArray arrayWithObject:kIupTableRowPasteboardType] owner:nil];
    [pboard setString:[NSString stringWithFormat:@"%ld", (long)[rows firstIndex]] forType:kIupTableRowPasteboardType];
    return YES;
  }

  NSRect row_rect = [tableView rectOfRow:[rows firstIndex]];
  return cocoaSourceDragAppWritePasteboard(ih, pboard, (int)NSMinX(row_rect), (int)NSMinY(row_rect)) ? YES : NO;
}
#endif

- (void)tableView:(NSTableView*)tableView draggingSession:(NSDraggingSession*)session
    endedAtPoint:(NSPoint)screen_point operation:(NSDragOperation)drag_operation
{
  if (!ih->data->show_dragdrop)
    cocoaSourceDragAppEnded(ih, drag_operation);
}

- (NSDragOperation)tableView:(NSTableView*)tableView validateDrop:(id<NSDraggingInfo>)info
    proposedRow:(NSInteger)row proposedDropOperation:(NSTableViewDropOperation)dropOperation
{
  NSPasteboard* paste_board = [info draggingPasteboard];

  if ([[paste_board types] containsObject:NSPasteboardTypeFileURL] && IupGetCallback(ih, "DROPFILES_CB"))
  {
    [tableView setDropRow:-1 dropOperation:NSTableViewDropOn];
    return NSDragOperationCopy;
  }

  if (cocoaTargetDropAppTypeAvailable(ih, paste_board))
  {
    [tableView setDropRow:-1 dropOperation:NSTableViewDropOn];
    cocoaTargetDropBaseDraggingUpdated(ih, info);
    return cocoaTargetDropOperationForInfo(info);
  }

  if (!ih->data->show_dragdrop)
    return NSDragOperationNone;
  if (dropOperation == NSTableViewDropOn)
    [tableView setDropRow:row dropOperation:NSTableViewDropAbove];
  return NSDragOperationMove;
}

- (BOOL)tableView:(NSTableView*)tableView acceptDrop:(id<NSDraggingInfo>)info
    row:(NSInteger)row dropOperation:(NSTableViewDropOperation)dropOperation
{
  NSPasteboard* paste_board = [info draggingPasteboard];

  if ([[paste_board types] containsObject:NSPasteboardTypeFileURL] && IupGetCallback(ih, "DROPFILES_CB"))
  {
    return cocoaTargetDropFilesFromInfo(ih, info, tableView) ? YES : NO;
  }

  if (cocoaTargetDropAppTypeAvailable(ih, paste_board))
  {
    NSPoint drop_point = [tableView convertPoint:[info draggingLocation] fromView:nil];
    return cocoaTargetDropBasePerformDropCallback(ih, info, paste_board, drop_point) ? YES : NO;
  }

  NSString* str = [paste_board stringForType:kIupTableRowPasteboardType];
  if (!str)
    return NO;

  int from = [str intValue];   /* 0-based source */
  int drop0 = (int)row;        /* 0-based insert-before */
  int is_ctrl = 0;
  if (iupTableCallDragDropCb(ih, from, drop0, &is_ctrl) != IUP_CONTINUE)
    return NO;

  int count = ih->data->num_lin;
  int to = (drop0 > from) ? drop0 - 1 : drop0;
  if (to >= count)
    to = count - 1;
  if (from == to || from < 0 || to < 0)
    return NO;

  IcocoaTableData* table_data = cocoaTableGetData(ih);
  if (table_data && table_data->data_array && !table_data->is_virtual_mode &&
      from < (int)[table_data->data_array count])
  {
    NSMutableArray* rowData = [[table_data->data_array objectAtIndex:from] retain];
    [table_data->data_array removeObjectAtIndex:from];
    [table_data->data_array insertObject:rowData atIndex:to];
    [rowData release];
  }

  iupTableMoveLinAttribs(ih, from + 1, to + 1);

  if (table_data && table_data->current_row > 0)
    table_data->current_row = to + 1;

  [tableView reloadData];
  [tableView selectRowIndexes:[NSIndexSet indexSetWithIndex:to] byExtendingSelection:NO];

  return YES;
}

- (void)tableView:(NSTableView*)tableView sortDescriptorsDidChange:(NSArray*)oldDescriptors
{
  IcocoaTableData* table_data = cocoaTableGetData(ih);
  if (!table_data || iupAttribGet(ih, "_IUPCOCOA_SORTBUSY"))
    return;

  NSArray* newDescriptors = [tableView sortDescriptors];
  if ([newDescriptors count] == 0)
    return;

  NSSortDescriptor* descriptor = [newDescriptors objectAtIndex:0];
  NSString* key = [descriptor key];
  int col_index = [key intValue];

  IFni sort_cb = (IFni)IupGetCallback(ih, "SORT_CB");
  if (sort_cb && sort_cb(ih, col_index + 1) == IUP_IGNORE)
  {
    /* NSTableView already moved its own indicator, so put it back */
    iupAttribSet(ih, "_IUPCOCOA_SORTBUSY", "1");
    [tableView setSortDescriptors:oldDescriptors];
    iupAttribSet(ih, "_IUPCOCOA_SORTBUSY", NULL);
    return;
  }

  if (table_data->is_virtual_mode)
    return;

  {
    NSMutableArray* rows = table_data->data_array;
    int num_lin = (int)[rows count];
    int* order = (int*)malloc((num_lin > 0 ? num_lin : 1) * sizeof(int));
    int* new_pos = (int*)malloc((num_lin + 1) * sizeof(int));
    NSMutableArray* indexes = [NSMutableArray arrayWithCapacity:(NSUInteger)num_lin];
    NSMutableArray* sorted_rows = [NSMutableArray arrayWithCapacity:(NSUInteger)num_lin];
    NSMutableIndexSet* selection = [NSMutableIndexSet indexSet];
    NSIndexSet* old_selection = [tableView selectedRowIndexes];
    int i, c;

    for (i = 0; i < num_lin; i++)
      [indexes addObject:[NSNumber numberWithInt:i]];

    [indexes sortWithOptions:NSSortStable usingComparator:^NSComparisonResult(NSNumber* n1, NSNumber* n2) {
      NSMutableArray* row1 = [rows objectAtIndex:(NSUInteger)[n1 intValue]];
      NSMutableArray* row2 = [rows objectAtIndex:(NSUInteger)[n2 intValue]];
      NSString* val1 = (col_index < (int)[row1 count]) ? [row1 objectAtIndex:col_index] : @"";
      NSString* val2 = (col_index < (int)[row2 count]) ? [row2 objectAtIndex:col_index] : @"";

      int cmp = iupStrCompare([val1 UTF8String], [val2 UTF8String], 0, 1);
      if (![descriptor ascending])
        cmp = -cmp;

      return cmp < 0 ? NSOrderedAscending : (cmp > 0 ? NSOrderedDescending : NSOrderedSame);
    }];

    for (i = 0; i < num_lin; i++)
    {
      order[i] = [[indexes objectAtIndex:(NSUInteger)i] intValue] + 1;
      new_pos[order[i]] = i + 1;
      [sorted_rows addObject:[rows objectAtIndex:(NSUInteger)(order[i] - 1)]];
      if ([old_selection containsIndex:(NSUInteger)(order[i] - 1)])
        [selection addIndex:(NSUInteger)i];
    }
    [rows setArray:sorted_rows];

    for (c = 1; c <= ih->data->num_col; c++)
    {
      char** images = (char**)malloc((num_lin > 0 ? num_lin : 1) * sizeof(char*));
      for (i = 0; i < num_lin; i++)
        images[i] = iupStrDup(iupAttribGetId2(ih, "_IUPCOCOA_CELLIMAGE", i + 1, c));
      for (i = 0; i < num_lin; i++)
        iupAttribSetStrId2(ih, "_IUPCOCOA_CELLIMAGE", i + 1, c, images[order[i] - 1]);
      for (i = 0; i < num_lin; i++)
      {
        if (images[i])
          free(images[i]);
      }
      free(images);
    }

    iupTableSortLinAttribs(ih, order);

    if (table_data->current_row > 0 && table_data->current_row <= num_lin)
      table_data->current_row = new_pos[table_data->current_row];

    [tableView reloadData];

    iupAttribSet(ih, "_IUPTABLE_IGNORE_SELECTION_CB", "1");
    [tableView selectRowIndexes:selection byExtendingSelection:NO];
    iupAttribSet(ih, "_IUPTABLE_IGNORE_SELECTION_CB", NULL);

    free(order);
    free(new_pos);
  }
}

@end

/* ========================================================================= */
/* Custom Table Row View for Background Colors                              */
/* ========================================================================= */

@interface IupCocoaTableRowView : NSTableRowView
{
  NSColor* customBackgroundColor;
}
- (void)setCustomBackgroundColor:(NSColor*)color;
@end

@implementation IupCocoaTableRowView

- (void)setCustomBackgroundColor:(NSColor*)color
{
  [customBackgroundColor release];
  customBackgroundColor = [color retain];
}

- (void)dealloc
{
  [customBackgroundColor release];
  [super dealloc];
}

- (void)setSelected:(BOOL)selected
{
  [super setSelected:selected];
  [self setNeedsDisplay:YES];
}

- (void)drawBackgroundInRect:(NSRect)dirtyRect
{
  if (customBackgroundColor && ![self isSelected])
  {
    [customBackgroundColor setFill];
    NSRectFill(dirtyRect);
  }
  else if (![self isSelected])
  {
    [super drawBackgroundInRect:dirtyRect];
  }
}

- (void)drawSelectionInRect:(NSRect)dirtyRect
{
  if (self.selectionHighlightStyle != NSTableViewSelectionHighlightStyleNone)
  {
    [[NSColor selectedContentBackgroundColor] setFill];
    NSRectFill(self.bounds);
  }
}

@end

/* ========================================================================= */
/* NSTableViewDelegate Protocol Implementation                               */
/* ========================================================================= */

@interface IupCocoaTableDelegate : NSObject <NSTableViewDelegate, NSTextFieldDelegate>
{
  Ihandle* ih;
}
- (id)initWithIhandle:(Ihandle*)ihandle;
@end

static NSInteger cocoaTableRowOfField(Ihandle* ih, NSTableView* tableView, NSView* field, NSInteger* col)
{
  NSView* cellView = [field superview];
  if (![cellView isKindOfClass:[IupCocoaTableCellView class]] || [(IupCocoaTableCellView*)cellView ih] != ih)
  {
    *col = -1;
    return -1;
  }
  *col = [tableView columnForView:cellView];
  return [tableView rowForView:cellView];
}

@implementation IupCocoaTableDelegate

- (id)initWithIhandle:(Ihandle*)ihandle
{
  self = [super init];
  if (self)
  {
    ih = ihandle;

    NSNotificationCenter* center = [NSNotificationCenter defaultCenter];
    [center addObserver:self
               selector:@selector(controlTextDidBeginEditing:)
                   name:NSControlTextDidBeginEditingNotification
                 object:nil];
    [center addObserver:self
               selector:@selector(controlTextDidEndEditing:)
                   name:NSControlTextDidEndEditingNotification
                 object:nil];
  }
  return self;
}

- (void)dealloc
{
  [[NSNotificationCenter defaultCenter] removeObserver:self];
  [super dealloc];
}

- (void)clipViewBoundsDidChange:(NSNotification*)notification
{
  (void)notification;
  if (ih && ih->handle)
    iupTableNotifyScroll(ih);
}

- (void)tableViewColumnDidResize:(NSNotification*)notification
{
  NSTableView* tableView = [notification object];
  NSTableColumn* column = [[notification userInfo] objectForKey:@"NSTableColumn"];
  NSInteger resized = [[tableView headerView] resizedColumn];
  NSArray* columns = [tableView tableColumns];

  if (!ih || resized < 0 || resized >= (NSInteger)[columns count] || [columns objectAtIndex:resized] != column)
    return;

  iupAttribSetStrId(ih, "_IUP_TABLE_EXPWIDTH", (int)resized + 1, "1");
  if (resized == ih->data->num_col - 1)
    cocoaTableUpdateResizingMasks(ih);
}

- (NSView*)tableView:(NSTableView*)tableView
    viewForTableColumn:(NSTableColumn*)tableColumn
    row:(NSInteger)row
{
  NSString* identifier = [tableColumn identifier];
  IupCocoaTableCellView* cellView = (IupCocoaTableCellView*)[tableView makeViewWithIdentifier:identifier owner:self];

  if (!cellView)
  {
    cellView = [[IupCocoaTableCellView alloc] initWithFrame:NSZeroRect];
    [cellView setIdentifier:identifier];
    [cellView setIh:ih];

    NSImageView* imageView = [[NSImageView alloc] initWithFrame:NSZeroRect];
    [imageView setImageFrameStyle:NSImageFrameNone];
    [imageView setImageAlignment:NSImageAlignCenter];
    [imageView setImageScaling:NSImageScaleProportionallyDown];
    [imageView setEditable:NO];
    [imageView setHidden:YES];
    [cellView setImageView:imageView];
    [cellView addSubview:imageView];
    [imageView release];

    NSTextField* textField = [[NSTextField alloc] initWithFrame:NSZeroRect];
    [textField setBordered:NO];
    [textField setDrawsBackground:NO];
    [textField setBezeled:NO];
    [[textField cell] setLineBreakMode:NSLineBreakByTruncatingTail];
    [textField setAutoresizingMask:NSViewWidthSizable | NSViewHeightSizable];
#ifdef GNUSTEP
    /* a selectable NSTextField swallows clicks on GNUstep and the table never sees them */
    [textField setSelectable:NO];
#endif

    [cellView setTextField:textField];
    [cellView addSubview:textField];
    [textField release];

    [cellView autorelease];
  }

  NSInteger col = [identifier integerValue];
  NSString* value = cocoaTableGetCellValue(ih, (int)row, (int)col);
  cellView.textField.stringValue = value;

  int col_1based = (int)col + 1;
  int row_1based = (int)row + 1;
  BOOL hasImage = NO;

  if (ih->data->show_image)
  {
    NSImage* ns_image = cocoaTableGetCellImage(ih, row_1based, col_1based);

    if (ns_image)
    {
      if (ih->data->fit_image)
        [[cellView imageView] setImageScaling:NSImageScaleProportionallyDown];
      else
        [[cellView imageView] setImageScaling:NSImageScaleNone];

      [[cellView imageView] setImage:ns_image];
      [[cellView imageView] setHidden:NO];
      hasImage = YES;

      if (!ih->data->fit_image && [ns_image size].height + 4.0 > [tableView rowHeight])
      {
        dispatch_async(dispatch_get_main_queue(), ^{
          if (iupObjectCheck(ih))
            cocoaTableFitRowToImage(ih, ns_image);
        });
      }
    }
    else
    {
      [[cellView imageView] setImage:nil];
      [[cellView imageView] setHidden:YES];
    }
  }
  else
  {
    [[cellView imageView] setImage:nil];
    [[cellView imageView] setHidden:YES];
  }

#ifdef GNUSTEP
  /* an editable NSTextField swallows clicks on GNUstep, it is enabled only while editing */
  [cellView.textField setEditable:NO];
#else
  [cellView.textField setEditable:cocoaTableIsCellEditable(ih, col_1based)];
#endif

  if ([cellView.textField delegate] != self)
    [cellView.textField setDelegate:self];

  IcocoaTableData* table_data = cocoaTableGetData(ih);
  NSNumber* colKey = @(col);
  NSValue* colInfoValue = [table_data->column_info objectForKey:colKey];

  NSTextAlignment alignment = NSTextAlignmentLeft; /* Default */

  if (colInfoValue)
  {
    IcocoaTableColumnInfo colInfo;
    [colInfoValue getValue:&colInfo];
    alignment = colInfo.alignment;
  }
  else
  {
    /* early rendering happens before NUMCOL completes, so read the attribute directly */
    char align_name[50];
    snprintf(align_name, sizeof(align_name), "ALIGNMENT%d", col_1based);
    char* align_str = iupAttribGet(ih, align_name);

    if (align_str)
    {
      if (iupStrEqualNoCase(align_str, "ARIGHT") || iupStrEqualNoCase(align_str, "RIGHT"))
        alignment = NSTextAlignmentRight;
      else if (iupStrEqualNoCase(align_str, "ACENTER") || iupStrEqualNoCase(align_str, "CENTER"))
        alignment = NSTextAlignmentCenter;
      else if (iupStrEqualNoCase(align_str, "ALEFT") || iupStrEqualNoCase(align_str, "LEFT"))
        alignment = NSTextAlignmentLeft;
    }
  }

  cellView.textField.alignment = alignment;

  BOOL isFocused = (table_data->current_row == row_1based && table_data->current_col == col_1based);

  if ([cellView isFocusedCell] != isFocused)
  {
    [cellView setIsFocusedCell:isFocused];
    [cellView setNeedsDisplay:YES];
  }

  BOOL isSelected = [tableView isRowSelected:row];
  cocoaTableApplyCellColors(ih, cellView, (int)row + 1, col_1based, isSelected);
  cocoaTableApplyCellFont(ih, cellView.textField, (int)row + 1, col_1based);

  NSRect cellFrame = [tableView frameOfCellAtColumn:col row:row];
  CGFloat xStart = 2.0;

  if (hasImage)
  {
    CGFloat imgSize = 16.0;
    CGFloat imgY = floor((cellFrame.size.height - imgSize) / 2.0);
    [[cellView imageView] setFrame:NSMakeRect(xStart, imgY, imgSize, imgSize)];
    xStart += imgSize + 4.0;
  }

  CGFloat textHeight = cocoaTableTextFieldHeight(cellView.textField);
#ifdef GNUSTEP
  if (textHeight <= 0 || textHeight > cellFrame.size.height) textHeight = cellFrame.size.height;
#endif
  CGFloat yOffset = floor((cellFrame.size.height - textHeight) / 2.0);
  NSRect textFrame;

  if (!hasImage && alignment == NSTextAlignmentCenter)
  {
    CGFloat tw = cellFrame.size.width; if (tw < 0) tw = 0;
    textFrame = NSMakeRect(0.0, yOffset, tw, textHeight);
  }
  else
  {
    CGFloat tw = cellFrame.size.width - xStart - 4.0; if (tw < 0) tw = 0;
    textFrame = NSMakeRect(xStart, yOffset, tw, textHeight);
  }

  [cellView.textField setFrame:textFrame];

  return cellView;
}

- (NSTableRowView*)tableView:(NSTableView*)tableView rowViewForRow:(NSInteger)row
{
  NSColor* bgcolor = cocoaTableGetRowBackgroundColor(ih, (int)row);

  static NSString* const kRowViewIdentifier = @"IupCocoaTableRowView";
  IupCocoaTableRowView* rowView = (IupCocoaTableRowView*)[tableView makeViewWithIdentifier:kRowViewIdentifier owner:self];

  if (!rowView)
  {
    rowView = [[IupCocoaTableRowView alloc] initWithFrame:NSZeroRect];
    rowView.identifier = kRowViewIdentifier;
    [rowView autorelease];
  }

  [rowView setCustomBackgroundColor:bgcolor];
  return rowView;
}

- (BOOL)tableView:(NSTableView*)tableView shouldSelectRow:(NSInteger)row
{
  (void)tableView;
  (void)row;
  return (iupStrEqualNoCase(iupAttribGetStr(ih, "SELECTIONMODE"), "NONE") || iupTableCellsMode(ih)) ? NO : YES;
}

- (void)tableViewSelectionDidChange:(NSNotification*)notification
{
  NSTableView* tableView = [notification object];
  NSInteger selectedRow = [tableView selectedRow];

  iupTableCallMultiSelectionCb(ih);

  /* NSTableView tracks no current column in row-selection mode, so it is tracked manually */
  IcocoaTableData* table_data = ICOCOA_TABLE_DATA(ih);
  int col = 1;
  if (table_data && table_data->current_col > 0)
    col = table_data->current_col;

  int old_focused_row = 0;
  int old_focused_col = 0;
  if (table_data)
  {
    old_focused_row = table_data->current_row;
    old_focused_col = table_data->current_col;
  }

  if (table_data && !iupAttribGet(ih, "_IUPTABLE_IGNORE_SELECTION_CB"))
    table_data->current_row = (int)(selectedRow + 1);

  if (table_data)
  {
    NSMutableIndexSet* rowsToReload = [NSMutableIndexSet indexSet];

    if (table_data->previous_selected_row >= 0 && table_data->previous_selected_row < [tableView numberOfRows])
      [rowsToReload addIndex:table_data->previous_selected_row];

    if (old_focused_row > 0)
    {
      int old_focused_row_0based = old_focused_row - 1;
      if (old_focused_row_0based >= 0 && old_focused_row_0based < [tableView numberOfRows])
        [rowsToReload addIndex:old_focused_row_0based];
    }
    if (table_data->current_row > 0)
    {
      int current_row_0based = table_data->current_row - 1;
      if (current_row_0based >= 0 && current_row_0based < [tableView numberOfRows])
        [rowsToReload addIndex:current_row_0based];
    }

    if ([rowsToReload count] > 0)
    {
      NSIndexSet* colIndexes = [NSIndexSet indexSetWithIndexesInRange:NSMakeRange(0, [tableView numberOfColumns])];
      [tableView reloadDataForRowIndexes:rowsToReload columnIndexes:colIndexes];
    }

    /* Defer setting selection until next run loop cycle when row views exist */
    if (selectedRow >= 0)
    {
      NSInteger row = selectedRow;
      dispatch_async(dispatch_get_main_queue(), ^{
        if (row >= [tableView numberOfRows])
          return;
        NSTableRowView* rowView = [tableView rowViewAtRow:row makeIfNecessary:NO];
        if (rowView)
        {
          [rowView setSelected:YES];
          [rowView setNeedsDisplay:YES];
        }
      });
    }

    table_data->previous_selected_row = (int)selectedRow;
    table_data->previous_focused_row = old_focused_row;
    table_data->previous_focused_col = old_focused_col;
  }

  IFnii enteritem_cb = (IFnii)IupGetCallback(ih, "ENTERITEM_CB");
  if (enteritem_cb && !iupAttribGet(ih, "_IUPTABLE_IGNORE_SELECTION_CB"))
  {
    enteritem_cb(ih, (int)selectedRow + 1, col);
  }
}

- (BOOL)tableView:(NSTableView*)tableView shouldEditTableColumn:(NSTableColumn*)tableColumn row:(NSInteger)row
{
  NSInteger colIndex = [[tableView tableColumns] indexOfObject:tableColumn];
  int col_1based = (int)colIndex + 1;

  if (!cocoaTableIsCellEditable(ih, col_1based))
  {
    return NO;
  }

  int lin = (int)row + 1;
  IFnii editbegin_cb = (IFnii)IupGetCallback(ih, "EDITBEGIN_CB");
  if (editbegin_cb)
  {
    int ret = editbegin_cb(ih, lin, col_1based);
    if (ret == IUP_IGNORE)
    {
      return NO;
    }
  }

  objc_setAssociatedObject(tableView, &kEditingRowKey, @(row), OBJC_ASSOCIATION_RETAIN);
  objc_setAssociatedObject(tableView, &kEditingColKey, @(colIndex), OBJC_ASSOCIATION_RETAIN);
  objc_setAssociatedObject(tableView, &kEditEndedKey, @(NO), OBJC_ASSOCIATION_RETAIN);

  return YES;
}

- (void)tableViewAction:(id)sender
{
  NSTableView* tableView = (NSTableView*)sender;

  NSInteger clickedRow = [tableView clickedRow];
  NSInteger clickedCol = [tableView clickedColumn];

  int lin = (clickedRow >= 0) ? (int)(clickedRow + 1) : 0;
  int col = (clickedCol >= 0) ? (int)(clickedCol + 1) : 0;

  if (clickedRow >= 0 && clickedCol >= 0)
  {
    if (cocoaTableIsCellEditable(ih, col))
    {
      NSNumber* editingRow = objc_getAssociatedObject(tableView, &kEditingRowKey);
      NSNumber* editingCol = objc_getAssociatedObject(tableView, &kEditingColKey);
      IFnii editbegin_cb = (IFnii)IupGetCallback(ih, "EDITBEGIN_CB");
      if (editbegin_cb && !(editingRow && editingCol && [editingRow integerValue] == clickedRow && [editingCol integerValue] == clickedCol))
      {
        int ret = editbegin_cb(ih, lin, col);
        if (ret == IUP_IGNORE)
          return;
      }

      objc_setAssociatedObject(tableView, &kEditingRowKey, @(clickedRow), OBJC_ASSOCIATION_RETAIN);
      objc_setAssociatedObject(tableView, &kEditingColKey, @(clickedCol), OBJC_ASSOCIATION_RETAIN);
      objc_setAssociatedObject(tableView, &kEditEndedKey, @(NO), OBJC_ASSOCIATION_RETAIN);
      objc_setAssociatedObject(tableView, &kEditBeginCalledKey, @(YES), OBJC_ASSOCIATION_RETAIN);

      cocoaTableBeginEdit(tableView, clickedCol, clickedRow, nil);
    }
  }
}

- (BOOL)control:(NSControl*)control textShouldBeginEditing:(NSText*)fieldEditor
{
  NSTableView* tableView = cocoaTableGetTableView(ih);

  NSNumber* existingRow = objc_getAssociatedObject(tableView, &kEditingRowKey);
  if (existingRow)
      return YES;

  NSInteger col;
  NSInteger row = cocoaTableRowOfField(ih, tableView, control, &col);

  if (row < 0 || col < 0) {
      IcocoaTableData* table_data = ICOCOA_TABLE_DATA(ih);
      if (table_data && table_data->current_row > 0 && table_data->current_col > 0) {
          row = table_data->current_row - 1;
          col = table_data->current_col - 1;
      }
  }

  if (row < 0 || col < 0) return YES;

  int lin = (int)row + 1;
  int col_1based = (int)col + 1;

  IFnii editbegin_cb = (IFnii)IupGetCallback(ih, "EDITBEGIN_CB");
  if (editbegin_cb)
  {
    if (editbegin_cb(ih, lin, col_1based) == IUP_IGNORE)
      return NO;
  }

  objc_setAssociatedObject(tableView, &kEditingRowKey, @(row), OBJC_ASSOCIATION_RETAIN);
  objc_setAssociatedObject(tableView, &kEditingColKey, @(col), OBJC_ASSOCIATION_RETAIN);
  objc_setAssociatedObject(tableView, &kEditEndedKey, @(NO), OBJC_ASSOCIATION_RETAIN);
  objc_setAssociatedObject(tableView, &kEditBeginCalledKey, @(YES), OBJC_ASSOCIATION_RETAIN);

  return YES;
}

- (BOOL)control:(NSControl*)control textShouldEndEditing:(NSText*)fieldEditor
{
  return YES;
}

- (BOOL)control:(NSControl*)control textView:(NSTextView*)textView doCommandBySelector:(SEL)commandSelector
{
#ifdef GNUSTEP
  /* GNUstep binds Escape to complete: */
  if (sel_isEqual(commandSelector, @selector(complete:)))
    commandSelector = @selector(cancelOperation:);
#endif
  if (sel_isEqual(commandSelector, @selector(cancelOperation:)))
  {
    NSTableView* tableView = cocoaTableGetTableView(ih);
    NSTextField* textField = (NSTextField*)control;
    NSNumber* nRow = objc_getAssociatedObject(tableView, &kEditingRowKey);
    NSNumber* nCol = objc_getAssociatedObject(tableView, &kEditingColKey);
    NSInteger row, col;

    if (nRow && nCol)
    {
      row = [nRow integerValue];
      col = [nCol integerValue];
    }
    else
    {
      row = cocoaTableRowOfField(ih, tableView, textField, &col);
    }

    if (row >= 0 && col >= 0)
    {
      int lin = (int)row + 1;
      int col_1based = (int)col + 1;

      NSString* currentValue = [textField stringValue];
      const char* value = [currentValue UTF8String];

      NSNumber* editBeginCalled = objc_getAssociatedObject(tableView, &kEditBeginCalledKey);

      if (editBeginCalled && [editBeginCalled boolValue])
      {
        IFniisi editend_cb = (IFniisi)IupGetCallback(ih, "EDITEND_CB");
        if (editend_cb)
          editend_cb(ih, lin, col_1based, (char*)value, 0);
      }

      objc_setAssociatedObject(tableView, &kEditEndedKey, @(YES), OBJC_ASSOCIATION_RETAIN);

      objc_setAssociatedObject(tableView, &kEditingRowKey, nil, OBJC_ASSOCIATION_RETAIN);
      objc_setAssociatedObject(tableView, &kEditingColKey, nil, OBJC_ASSOCIATION_RETAIN);
      objc_setAssociatedObject(tableView, &kEditBeginCalledKey, nil, OBJC_ASSOCIATION_RETAIN);

      NSString* original = cocoaTableGetCellValue(ih, (int)row, (int)col);
      if (original) [textField setStringValue:original];
    }

#ifdef GNUSTEP
    [textField abortEditing];
    [[tableView window] makeFirstResponder:tableView];
    return YES;
#else
    return NO;
#endif
  }

  return NO;
}

- (void)controlTextDidBeginEditing:(NSNotification*)notification
{
  NSTableView* tableView = cocoaTableGetTableView(ih);

  NSTextField* textField = [notification object];
  if (![textField isKindOfClass:[NSView class]] || ![textField isDescendantOf:tableView])
    return;
  NSInteger col;
  NSInteger row = cocoaTableRowOfField(ih, tableView, textField, &col);
  if (row < 0 || col < 0)
    return;

  NSNumber* existingRow = objc_getAssociatedObject(tableView, &kEditingRowKey);
  if (existingRow)
      return;

  int lin = (int)row + 1;
  int col_1based = (int)col + 1;

  IFnii editbegin_cb = (IFnii)IupGetCallback(ih, "EDITBEGIN_CB");
  if (editbegin_cb)
  {
    editbegin_cb(ih, lin, col_1based);
  }

  objc_setAssociatedObject(tableView, &kEditingRowKey, @(row), OBJC_ASSOCIATION_RETAIN);
  objc_setAssociatedObject(tableView, &kEditingColKey, @(col), OBJC_ASSOCIATION_RETAIN);
  objc_setAssociatedObject(tableView, &kEditEndedKey, @(NO), OBJC_ASSOCIATION_RETAIN);
  objc_setAssociatedObject(tableView, &kEditBeginCalledKey, @(YES), OBJC_ASSOCIATION_RETAIN);
}

- (void)controlTextDidChange:(NSNotification*)notification
{
  NSTableView* tableView = cocoaTableGetTableView(ih);
  NSTextField* textField = [notification object];
  NSNumber* editingRow = objc_getAssociatedObject(tableView, &kEditingRowKey);
  NSNumber* editingCol = objc_getAssociatedObject(tableView, &kEditingColKey);
  NSText* editor = [[notification userInfo] objectForKey:@"NSFieldEditor"];
  if (!editingRow || !editingCol || !editor)
    return;

  int lin = (int)[editingRow integerValue] + 1;
  int col = (int)[editingCol integerValue] + 1;
  NSString* text = [[[editor string] copy] autorelease];
  NSString* last = objc_getAssociatedObject(textField, &kEditTextKey);
  if (!last)
  {
    char* value = iupdrvTableGetCellValue(ih, lin, col);
    last = value ? [NSString stringWithUTF8String:value] : @"";
  }

  IFniis cb = (IFniis)IupGetCallback(ih, "EDITCHANGED_CB");
  if (cb && cb(ih, lin, col, (char*)[text UTF8String]) == IUP_IGNORE)
  {
    NSInteger pos = (NSInteger)[editor selectedRange].location;
    NSInteger added = (NSInteger)[text length] - (NSInteger)[last length];
    if (added > 0)
      pos -= added;
    [editor setString:last];
    [editor setSelectedRange:NSMakeRange(pos > 0 ? (NSUInteger)pos : 0, 0)];
    return;
  }

  objc_setAssociatedObject(textField, &kEditTextKey, text, OBJC_ASSOCIATION_RETAIN);
}

- (void)controlTextDidEndEditing:(NSNotification*)notification
{
  NSTableView* tableView = cocoaTableGetTableView(ih);
  NSTextField* textField = [notification object];
  if (![textField isKindOfClass:[NSView class]] || ![textField isDescendantOf:tableView])
    return;
  objc_setAssociatedObject(textField, &kEditTextKey, nil, OBJC_ASSOCIATION_RETAIN);
#ifdef GNUSTEP
  [textField setEditable:NO];
  [textField setSelectable:NO];
  [[tableView window] performSelector:@selector(makeFirstResponder:) withObject:tableView afterDelay:0];
#endif

  NSInteger col;
  NSInteger row = cocoaTableRowOfField(ih, tableView, textField, &col);
  if (row < 0 || col < 0)
  {
    NSNumber* editBeginCalled = objc_getAssociatedObject(tableView, &kEditBeginCalledKey);
    if (editBeginCalled && [editBeginCalled boolValue])
    {
      objc_setAssociatedObject(tableView, &kEditEndedKey, @(YES), OBJC_ASSOCIATION_RETAIN);
      objc_setAssociatedObject(tableView, &kEditingRowKey, nil, OBJC_ASSOCIATION_RETAIN);
      objc_setAssociatedObject(tableView, &kEditingColKey, nil, OBJC_ASSOCIATION_RETAIN);
      objc_setAssociatedObject(tableView, &kEditBeginCalledKey, nil, OBJC_ASSOCIATION_RETAIN);
    }
    return;
  }

  NSNumber* editEnded = objc_getAssociatedObject(tableView, &kEditEndedKey);
  if (editEnded && [editEnded boolValue])
      return;

  NSNumber* nRow = objc_getAssociatedObject(tableView, &kEditingRowKey);
  NSNumber* nCol = objc_getAssociatedObject(tableView, &kEditingColKey);
  if (nRow && nCol) {
      row = [nRow integerValue];
      col = [nCol integerValue];
  }

  objc_setAssociatedObject(tableView, &kEditEndedKey, @(YES), OBJC_ASSOCIATION_RETAIN);

  objc_setAssociatedObject(tableView, &kEditingRowKey, nil, OBJC_ASSOCIATION_RETAIN);
  objc_setAssociatedObject(tableView, &kEditingColKey, nil, OBJC_ASSOCIATION_RETAIN);
  objc_setAssociatedObject(tableView, &kEditBeginCalledKey, nil, OBJC_ASSOCIATION_RETAIN);

  if (row < 0 || col < 0) return;

  int lin = (int)row + 1;
  int col_1based = (int)col + 1;

  NSString* newValStr = [textField stringValue];
  const char* value = [newValStr UTF8String];

  int apply = 1;
  NSDictionary* userInfo = [notification userInfo];
  if (userInfo) {
      NSNumber* movement = [userInfo objectForKey:@"NSTextMovement"];
      /* NSCancelTextMovement = 0x17 (ESC key) */
      if (movement && [movement intValue] == 0x17)
          apply = 0;
  }

  IFniisi editend_cb = (IFniisi)IupGetCallback(ih, "EDITEND_CB");
  if (editend_cb)
  {
    int ret = editend_cb(ih, lin, col_1based, (char*)value, apply);
    if (ret == IUP_IGNORE)
    {
      /* the field editor is already closing here, so only the visual value can be reverted */
       NSString* original = cocoaTableGetCellValue(ih, (int)row, (int)col);
       if (original) [textField setStringValue:original];
       return;
    }
  }

  if (apply)
  {
    char* old_value_ptr = iupdrvTableGetCellValue(ih, lin, col_1based);
    char* old_value = old_value_ptr ? iupStrDup(old_value_ptr) : NULL;

    cocoaTableSetCellValue(ih, (int)row, (int)col, value);

    if (cocoaTableValueChanged(old_value, value))
    {
      IFnii valuechanged_cb = (IFnii)IupGetCallback(ih, "VALUECHANGED_CB");
      if (valuechanged_cb)
        valuechanged_cb(ih, lin, col_1based);
    }

    if (old_value)
      free(old_value);
  }
}

- (void)tableView:(NSTableView*)tableView didDragTableColumn:(NSTableColumn*)tableColumn
{
  if (!ih) return;

  NSArray* columns = [tableView tableColumns];
  NSInteger new_native_pos = [columns indexOfObject:tableColumn];
  if (new_native_pos == NSNotFound) return;

  NSNumber* stored = objc_getAssociatedObject(tableColumn, "iup_col");
  int old_pos = stored ? [stored intValue] : 0;
  if (old_pos <= 0) return;

  int new_pos = (int)new_native_pos + 1;
  if (old_pos == new_pos) return;

  [tableView moveColumn:new_pos - 1 toColumn:old_pos - 1];

  IFnii cb = (IFnii)IupGetCallback(ih, "REORDER_CB");
  int ret = cb ? cb(ih, old_pos, new_pos) : IUP_DEFAULT;
  if (ret != IUP_IGNORE)
    cocoaTableMoveColumn(ih, tableView, old_pos, new_pos, 1);
  if (ret == IUP_CLOSE)
    IupExitLoop();
}

@end

/* ========================================================================= */
/* Attribute Get/Set Functions                                               */
/* ========================================================================= */

static int cocoaTableSetNumColAttrib(Ihandle* ih, const char* value)
{
  if (!ih->handle)
    return 0;

  int num_col = 0;
  if (iupStrToInt(value, &num_col))
  {
    IcocoaTableData* table_data = cocoaTableGetData(ih);
    NSTableView* tableView = cocoaTableGetTableView(ih);

    NSArray* columns = [[[tableView tableColumns] copy] autorelease];
    int old_count = (int)[columns count];
    for (int i = num_col; i < old_count; i++)
    {
      [tableView removeTableColumn:[columns objectAtIndex:i]];
      [table_data->column_info removeObjectForKey:@(i)];
      iupAttribSetId(ih, "_IUP_TABLE_EXPWIDTH", i + 1, NULL);
    }

    if ([[tableView sortDescriptors] count] > 0 && [[[[tableView sortDescriptors] objectAtIndex:0] key] intValue] >= num_col)
    {
      iupAttribSet(ih, "_IUPCOCOA_SORTBUSY", "1");
      [tableView setSortDescriptors:[NSArray array]];
      iupAttribSet(ih, "_IUPCOCOA_SORTBUSY", NULL);
    }

    for (NSMutableArray* row in table_data->data_array)
    {
      if ((int)[row count] > num_col)
        [row removeObjectsInRange:NSMakeRange(num_col, [row count] - num_col)];
    }

    for (int i = num_col + 1; i <= old_count; i++)
      iupAttribSetId(ih, "_IUPCOCOA_COLTITLE", i, NULL);

    for (int i = old_count; i < num_col; i++)
    {
      NSString* identifier = [NSString stringWithFormat:@"%d", i];
      NSTableColumn* column = [[NSTableColumn alloc] initWithIdentifier:identifier];
      char* col_title = iupAttribGetId(ih, "_IUPCOCOA_COLTITLE", i + 1);

      IupCocoaTableHeaderCell* headerCell = [[IupCocoaTableHeaderCell alloc] initTextCell:col_title ? iupcocoaStrToNSString(col_title) : [NSString stringWithFormat:@"Col %d", i + 1]];
      [column setHeaderCell:headerCell];
      [headerCell release];

      char align_name[50];
      snprintf(align_name, sizeof(align_name), "ALIGNMENT%d", i + 1);
      char* align_str = iupAttribGet(ih, align_name);

      NSTextAlignment alignment = NSTextAlignmentLeft; /* Default */
      if (align_str)
      {
        if (iupStrEqualNoCase(align_str, "ARIGHT") || iupStrEqualNoCase(align_str, "RIGHT"))
          alignment = NSTextAlignmentRight;
        else if (iupStrEqualNoCase(align_str, "ACENTER") || iupStrEqualNoCase(align_str, "CENTER"))
          alignment = NSTextAlignmentCenter;
        else if (iupStrEqualNoCase(align_str, "ALEFT") || iupStrEqualNoCase(align_str, "LEFT"))
          alignment = NSTextAlignmentLeft;
      }

      [column.headerCell setAlignment:alignment];

      char width_name[50];
      snprintf(width_name, sizeof(width_name), "RASTERWIDTH%d", i + 1);
      char* width_str = iupAttribGet(ih, width_name);
      if (!width_str)
      {
        snprintf(width_name, sizeof(width_name), "WIDTH%d", i + 1);
        width_str = iupAttribGet(ih, width_name);
      }

      /* WIDTH%d is purged from the hash post-map; record an explicit-width marker for later passes. */
      char expwidth_name[50];
      snprintf(expwidth_name, sizeof(expwidth_name), "_IUP_TABLE_EXPWIDTH%d", i + 1);
      iupAttribSetStr(ih, expwidth_name, width_str ? "1" : NULL);

      if (width_str)
      {
        int width_val = 0;
        if (iupStrToInt(width_str, &width_val) && width_val > 0)
          [column setWidth:width_val];
      }
      else
        [column sizeToFit];

      if (ih->data->sortable)
      {
        NSSortDescriptor* sortDescriptor = [[NSSortDescriptor alloc] initWithKey:identifier ascending:YES];
        [column setSortDescriptorPrototype:sortDescriptor];
        [sortDescriptor release];
      }

      [tableView addTableColumn:column];
      objc_setAssociatedObject(column, "iup_col", [NSNumber numberWithInt:i + 1], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
      [column release];

      IcocoaTableColumnInfo colInfo;
      colInfo.title = [[NSString stringWithFormat:@"Col %d", i + 1] retain];
      colInfo.width = 80.0;
      colInfo.alignment = alignment;
      colInfo.sortable = ih->data->sortable ? YES : NO;
      colInfo.resizable = ih->data->user_resize ? YES : NO;

      NSValue* colInfoValue = [NSValue valueWithBytes:&colInfo objCType:@encode(IcocoaTableColumnInfo)];
      [table_data->column_info setObject:colInfoValue forKey:@(i)];
    }

    ih->data->num_col = num_col;
    cocoaTableUpdateResizingMasks(ih);
    return 1;
  }

  return 0;
}

static int cocoaTableSetNumLinAttrib(Ihandle* ih, const char* value)
{
  if (!ih->handle)
    return 0;

  int num_lin = 0;
  if (iupStrToInt(value, &num_lin))
  {
    IcocoaTableData* table_data = cocoaTableGetData(ih);
    if (table_data && (int)[table_data->data_array count] > num_lin)
      [table_data->data_array removeObjectsInRange:NSMakeRange(num_lin, [table_data->data_array count] - num_lin)];

    ih->data->num_lin = num_lin;

    NSTableView* tableView = cocoaTableGetTableView(ih);
#ifdef GNUSTEP
    if (num_lin < [tableView numberOfRows])
      iupcocoaReloadTableView(tableView);
    else
#endif
    if (num_lin != [tableView numberOfRows])
      [tableView noteNumberOfRowsChanged];
    return 1;
  }

  return 0;
}

/* ========================================================================= */
/* Driver-Specific Attribute Handlers                                       */
/* ========================================================================= */

static int cocoaTableSetSortableAttrib(Ihandle* ih, const char* value)
{
  BOOL sortable = iupStrBoolean(value);
  ih->data->sortable = sortable;

  if (!ih->handle)
    return 0;

  NSTableView* tableView = cocoaTableGetTableView(ih);

  NSArray* columns = [tableView tableColumns];
  for (NSTableColumn* column in columns)
  {
    if (sortable)
    {
      NSString* identifier = [column identifier];
      NSSortDescriptor* sortDescriptor = [[NSSortDescriptor alloc] initWithKey:identifier ascending:YES];
      [column setSortDescriptorPrototype:sortDescriptor];
      [sortDescriptor release];
    }
    else
    {
      [column setSortDescriptorPrototype:nil];
    }
  }

  if (!sortable && [[tableView sortDescriptors] count] > 0)
  {
    iupAttribSet(ih, "_IUPCOCOA_SORTBUSY", "1");
    [tableView setSortDescriptors:[NSArray array]];
    iupAttribSet(ih, "_IUPCOCOA_SORTBUSY", NULL);
    [[tableView headerView] setNeedsDisplay:YES];
  }

  return 1;
}

static int cocoaTableSetUserResizeAttrib(Ihandle* ih, const char* value)
{
  BOOL resizable = iupStrBoolean(value);
  ih->data->user_resize = resizable;

  if (!ih->handle)
    return 0;

  cocoaTableUpdateResizingMasks(ih);
  return 1;
}

static int cocoaTableSetReorderAttrib(Ihandle* ih, const char* value)
{
  BOOL reorder = iupStrBoolean(value);
  ih->data->allow_reorder = reorder;

  if (!ih->handle)
    return 0;

  NSTableView* tableView = cocoaTableGetTableView(ih);

  [tableView setAllowsColumnReordering:reorder];

  return 1;
}

/* ========================================================================= */
/* Driver Functions - Table Structure                                       */
/* ========================================================================= */

static int cocoaTableFollowPos(int cur, int pos, int delta, int count)
{
  if (cur <= 0)
    return cur;
  if (cur >= pos && !(delta < 0 && cur == pos))
    cur += delta;
  if (cur > count)
    cur = count;
  return cur;
}

/* sizeToFit only fits the header cell, and the rows can arrive after the columns are created */
static void cocoaTableAutoSizeColumns(Ihandle* ih)
{
  NSTableView* tableView = cocoaTableGetTableView(ih);
  NSArray* columns;
  NSFont* font;
  BOOL changed = NO;

  if (!tableView)
    return;

  columns = [tableView tableColumns];
  font = [NSFont systemFontOfSize:[NSFont systemFontSize]];

  for (int col_index = 0; col_index < ih->data->num_col && col_index < (int)[columns count]; col_index++)
  {
    NSTableColumn* column = [columns objectAtIndex:col_index];
    CGFloat width;
    char expwidth_name[50];
    snprintf(expwidth_name, sizeof(expwidth_name), "_IUP_TABLE_EXPWIDTH%d", col_index + 1);
    if (iupAttribGet(ih, expwidth_name))
      continue;

    width = cocoaTableCalculateColumnWidth(ih, col_index, font);
    if (width != [column width])
    {
      [column setWidth:width];
      changed = YES;
    }
  }

#ifdef GNUSTEP
  /* GNUstep keeps the cell views where the old column widths put them */
  if (changed)
    [tableView reloadData];
#else
  (void)changed;
#endif

  cocoaTableUpdateResizingMasks(ih);
}

static void cocoaTableQueueAutoSize(Ihandle* ih)
{
  IcocoaTableData* table_data = cocoaTableGetData(ih);

  Ihandle** ticket;

  if (!table_data || !ih->handle || table_data->autosize_ticket)
    return;

  ticket = malloc(sizeof(Ihandle*));
  if (!ticket)
    return;

  /* The block must not trust ih: the table may be unmapped or destroyed before
     the main queue runs, and its address reused by another element. The ticket
     is cleared when the table's data is freed. */
  *ticket = ih;
  table_data->autosize_ticket = ticket;
  dispatch_async(dispatch_get_main_queue(), ^{
    Ihandle* table = *ticket;
    free(ticket);
    if (table)
    {
      cocoaTableGetData(table)->autosize_ticket = NULL;
      cocoaTableAutoSizeColumns(table);
    }
  });
}

static void cocoaTableResizeCols(Ihandle* ih, int num_col, int pos, int delta, int focus_col)
{
  IcocoaTableData* table_data = cocoaTableGetData(ih);

  if (num_col < 0)
    num_col = 0;

  ih->data->num_col = num_col;

  if (ih->handle)
    cocoaTableSetNumColAttrib(ih, iupStrReturnInt(num_col));

  if (table_data)
    table_data->current_col = cocoaTableFollowPos(focus_col, pos, delta, num_col);
  cocoaTableQueueAutoSize(ih);
}

IUP_SDK_API void iupdrvTableSetNumCol(Ihandle* ih, int num_col)
{
  IcocoaTableData* table_data = cocoaTableGetData(ih);
  cocoaTableResizeCols(ih, num_col, num_col + 1, 0, table_data ? table_data->current_col : 0);
}

static void cocoaTableResizeLins(Ihandle* ih, int num_lin, int pos, int delta)
{
  IcocoaTableData* table_data = cocoaTableGetData(ih);
  NSTableView* tableView = cocoaTableGetTableView(ih);
  NSMutableIndexSet* selection = nil;
  int first_changed;

  if (num_lin < 0)
    num_lin = 0;

  first_changed = delta ? pos : (num_lin < ih->data->num_lin ? num_lin : ih->data->num_lin) + 1;

  if (tableView)
    selection = [[[tableView selectedRowIndexes] mutableCopy] autorelease];

  ih->data->num_lin = num_lin;

  if (ih->handle)
  {
    cocoaTableSetNumLinAttrib(ih, iupStrReturnInt(num_lin));
    if (delta)
      iupcocoaReloadTableView(tableView);
  }

  if (selection)
  {
    if (delta < 0)
      [selection removeIndex:(NSUInteger)(pos - 1)];
    if (delta)
      [selection shiftIndexesStartingAtIndex:(NSUInteger)(delta < 0 ? pos : pos - 1) by:delta];
    [selection removeIndexesInRange:NSMakeRange((NSUInteger)num_lin, NSNotFound - (NSUInteger)num_lin)];
    [tableView selectRowIndexes:selection byExtendingSelection:NO];
  }

  if (table_data)
  {
    table_data->current_row = cocoaTableFollowPos(table_data->current_row, pos, delta, num_lin);
    if (tableView)
      [tableView setNeedsDisplay:YES];

    if (first_changed <= COCOA_TABLE_AUTOSIZE_ROWS)
      cocoaTableQueueAutoSize(ih);
  }
}

IUP_SDK_API void iupdrvTableSetNumLin(Ihandle* ih, int num_lin)
{
  cocoaTableResizeLins(ih, num_lin, num_lin + 1, 0);
}

static void cocoaTableShiftLinImages(Ihandle* ih, int from_lin, int to_lin)
{
  int c, l, step = (from_lin < to_lin) ? 1 : -1;
  for (c = 1; c <= ih->data->num_col; c++)
  {
    char* saved = iupStrDup(iupAttribGetId2(ih, "_IUPCOCOA_CELLIMAGE", from_lin, c));
    for (l = from_lin; l != to_lin; l += step)
      iupAttribSetStrId2(ih, "_IUPCOCOA_CELLIMAGE", l, c, iupAttribGetId2(ih, "_IUPCOCOA_CELLIMAGE", l + step, c));
    iupAttribSetStrId2(ih, "_IUPCOCOA_CELLIMAGE", to_lin, c, saved);
    if (saved) free(saved);
  }
}

IUP_SDK_API void iupdrvTableAddCol(Ihandle* ih, int pos)
{
  NSTableView* tableView = cocoaTableGetTableView(ih);
  IcocoaTableData* table_data = cocoaTableGetData(ih);
  int focus_col = table_data ? table_data->current_col : 0;
  iupdrvTableSetNumCol(ih, ih->data->num_col + 1);
  if (tableView && pos < ih->data->num_col)
    cocoaTableMoveColumn(ih, tableView, ih->data->num_col, pos, 0);
  if (table_data)
    table_data->current_col = cocoaTableFollowPos(focus_col, pos, 1, ih->data->num_col);
}

IUP_SDK_API void iupdrvTableDelCol(Ihandle* ih, int pos)
{
  NSTableView* tableView = cocoaTableGetTableView(ih);
  IcocoaTableData* table_data = cocoaTableGetData(ih);
  int focus_col = table_data ? table_data->current_col : 0;
  if (ih->data->num_col < 1)
    return;
  if (tableView && pos < ih->data->num_col)
    cocoaTableMoveColumn(ih, tableView, pos, ih->data->num_col, 0);
  cocoaTableResizeCols(ih, ih->data->num_col - 1, pos, -1, focus_col);
}

IUP_SDK_API void iupdrvTableAddLin(Ihandle* ih, int pos)
{
  IcocoaTableData* table_data = cocoaTableGetData(ih);
  if (table_data && !table_data->is_virtual_mode && pos - 1 < (int)[table_data->data_array count])
  {
    NSMutableArray* row = [[NSMutableArray alloc] init];
    [table_data->data_array insertObject:row atIndex:pos - 1];
    [row release];
  }
  cocoaTableShiftLinImages(ih, ih->data->num_lin + 1, pos);
  cocoaTableResizeLins(ih, ih->data->num_lin + 1, pos, 1);
}

IUP_SDK_API void iupdrvTableDelLin(Ihandle* ih, int pos)
{
  IcocoaTableData* table_data = cocoaTableGetData(ih);
  if (ih->data->num_lin < 1)
    return;
  if (table_data && !table_data->is_virtual_mode && pos - 1 < (int)[table_data->data_array count])
    [table_data->data_array removeObjectAtIndex:pos - 1];
  cocoaTableShiftLinImages(ih, pos, ih->data->num_lin);
  {
    int c;
    for (c = 1; c <= ih->data->num_col; c++)
      iupAttribSetId2(ih, "_IUPCOCOA_CELLIMAGE", ih->data->num_lin, c, NULL);
  }
  cocoaTableResizeLins(ih, ih->data->num_lin - 1, pos, -1);
}

/* ========================================================================= */
/* Driver Functions - Cell Operations                                       */
/* ========================================================================= */

IUP_SDK_API void iupdrvTableSetCellValue(Ihandle* ih, int lin, int col, const char* value)
{
  IcocoaTableData* table_data = cocoaTableGetData(ih);
  if (!table_data)
    return;

  if (lin < 1 || lin > ih->data->num_lin || col < 1 || col > ih->data->num_col)
    return;

  cocoaTableSetCellValue(ih, lin - 1, col - 1, value);

  NSTableView* tableView = cocoaTableGetTableView(ih);
  if (tableView)
  {
    NSIndexSet* rowSet = [NSIndexSet indexSetWithIndex:(lin - 1)];
    NSIndexSet* colSet = [NSIndexSet indexSetWithIndex:(col - 1)];
    [tableView reloadDataForRowIndexes:rowSet columnIndexes:colSet];
  }
  cocoaTableQueueAutoSize(ih);
}

IUP_SDK_API char* iupdrvTableGetCellValue(Ihandle* ih, int lin, int col)
{
  IcocoaTableData* table_data = cocoaTableGetData(ih);
  if (!table_data)
    return NULL;

  if (lin < 1 || lin > ih->data->num_lin || col < 1 || col > ih->data->num_col)
    return NULL;

  NSString* value = cocoaTableGetCellValue(ih, lin - 1, col - 1);
  if (value && [value length] > 0)
  {
    return iupStrReturnStr([value UTF8String]);
  }

  return NULL;
}

IUP_SDK_API void iupdrvTableSetCellImage(Ihandle* ih, int lin, int col, const char* image)
{
  IcocoaTableData* table_data = cocoaTableGetData(ih);
  if (!table_data)
    return;

  if (lin < 1 || lin > ih->data->num_lin || col < 1 || col > ih->data->num_col)
    return;

  if (table_data->is_virtual_mode)
    return;

  iupAttribSetStrId2(ih, "_IUPCOCOA_CELLIMAGE", lin, col, image);

  NSTableView* tableView = cocoaTableGetTableView(ih);
  if (tableView)
  {
    cocoaTableFitRowToImage(ih, cocoaTableGetCellImage(ih, lin, col));
    [tableView reloadDataForRowIndexes:[NSIndexSet indexSetWithIndex:lin - 1]
                         columnIndexes:[NSIndexSet indexSetWithIndex:col - 1]];
  }
  cocoaTableQueueAutoSize(ih);
}

/* ========================================================================= */
/* Driver Functions - Column Operations                                     */
/* ========================================================================= */

IUP_SDK_API void iupdrvTableSetColTitle(Ihandle* ih, int col, const char* title)
{
  NSTableView* tableView = cocoaTableGetTableView(ih);
  if (!tableView)
    return;

  if (col < 1 || col > ih->data->num_col)
    return;

  NSArray* columns = [tableView tableColumns];
  if (col - 1 < [columns count])
  {
    NSTableColumn* column = [columns objectAtIndex:(col - 1)];
    NSString* titleStr = title ? iupcocoaStrToNSString(title) : @"";
    iupAttribSetStrId(ih, "_IUPCOCOA_COLTITLE", col, title);
    [column.headerCell setStringValue:titleStr];

    int col_index = col - 1;

    /* explicit-width marker (see cocoaTableSetNumColAttrib), not WIDTH%d */
    char expwidth_name[50];
    snprintf(expwidth_name, sizeof(expwidth_name), "_IUP_TABLE_EXPWIDTH%d", col);
    int has_explicit_width = iupAttribGet(ih, expwidth_name) != NULL;

    if (!has_explicit_width)
    {
      NSFont* font = [NSFont systemFontOfSize:[NSFont systemFontSize]];
      [column setWidth:cocoaTableCalculateColumnWidth(ih, col_index, font)];
      cocoaTableQueueAutoSize(ih);
    }
  }
}

IUP_SDK_API char* iupdrvTableGetColTitle(Ihandle* ih, int col)
{
  if (col < 1 || col > ih->data->num_col)
    return NULL;

  return iupAttribGetId(ih, "_IUPCOCOA_COLTITLE", col);
}

IUP_SDK_API void iupdrvTableSetSortSign(Ihandle* ih, int col, int sign)
{
  NSTableView* tableView = cocoaTableGetTableView(ih);
  if (!tableView || col < 1 || col > ih->data->num_col)
    return;

  /* the header cell reads the descriptor, the delegate must not sort the rows again */
  iupAttribSet(ih, "_IUPCOCOA_SORTBUSY", "1");

  if (sign == 0)
    [tableView setSortDescriptors:[NSArray array]];
  else
  {
    NSSortDescriptor* descriptor = [NSSortDescriptor sortDescriptorWithKey:[NSString stringWithFormat:@"%d", col - 1]
                                                                ascending:(sign > 0)];
    [tableView setSortDescriptors:[NSArray arrayWithObject:descriptor]];
  }

  iupAttribSet(ih, "_IUPCOCOA_SORTBUSY", NULL);

  [[tableView headerView] setNeedsDisplay:YES];
}

IUP_SDK_API int iupdrvTableGetSortSign(Ihandle* ih, int col)
{
  NSTableView* tableView = cocoaTableGetTableView(ih);
  NSArray* descriptors;

  if (!tableView || col < 1 || col > ih->data->num_col)
    return 0;

  descriptors = [tableView sortDescriptors];
  if ([descriptors count] == 0)
    return 0;

  NSSortDescriptor* descriptor = [descriptors objectAtIndex:0];
  if ([[descriptor key] intValue] != col - 1)
    return 0;

  return [descriptor ascending] ? 1 : -1;
}

IUP_SDK_API void iupdrvTableSetColWidth(Ihandle* ih, int col, int width)
{
  NSTableView* tableView = cocoaTableGetTableView(ih);
  if (!tableView)
    return;

  if (col < 1 || col > ih->data->num_col)
    return;

  NSArray* columns = [tableView tableColumns];
  if (col - 1 < [columns count])
  {
    NSTableColumn* column = [columns objectAtIndex:(col - 1)];

    [column setWidth:width];

    char expwidth_name[50];
    snprintf(expwidth_name, sizeof(expwidth_name), "_IUP_TABLE_EXPWIDTH%d", col);
    iupAttribSetStr(ih, expwidth_name, "1");

    cocoaTableUpdateResizingMasks(ih);
  }
}

IUP_SDK_API int iupdrvTableGetColWidth(Ihandle* ih, int col)
{
  NSTableView* tableView = cocoaTableGetTableView(ih);
  if (!tableView)
    return 0;

  if (col < 1 || col > ih->data->num_col)
    return 0;

  NSArray* columns = [tableView tableColumns];
  if (col - 1 < [columns count])
  {
    NSTableColumn* column = [columns objectAtIndex:(col - 1)];
    return (int)[column width];
  }

  return 0;
}

/* ========================================================================= */
/* Driver Functions - Selection                                             */
/* ========================================================================= */

IUP_SDK_API void iupdrvTableSetFocusCell(Ihandle* ih, int lin, int col)
{
  NSTableView* tableView = cocoaTableGetTableView(ih);
  if (!tableView)
    return;

  if (lin < 1 || lin > ih->data->num_lin || col < 1 || col > ih->data->num_col)
    return;

  int row = lin - 1;
  int column = col - 1;

  IcocoaTableData* table_data = ICOCOA_TABLE_DATA(ih);
  if (table_data)
  {
    table_data->current_row = lin;
    table_data->current_col = col;
  }

  if (iupAttribGet(ih, "_IUPCOCOA_TABLE_LAIDOUT"))
  {
    [tableView scrollRowToVisible:row];
    [tableView scrollColumnToVisible:column];
  }
  else
    iupAttribSetStrf(ih, "_IUPCOCOA_TABLE_SCROLLTO", "%d:%d", row, column);
  if (!iupStrEqualNoCase(iupAttribGetStr(ih, "SELECTIONMODE"), "NONE") && !iupTableCellsMode(ih))
    [tableView selectRowIndexes:[NSIndexSet indexSetWithIndex:row] byExtendingSelection:NO];
  else
    iupdrvTableUpdateCellStyle(ih, 0, 0);
}

IUP_SDK_API void iupdrvTableGetFocusCell(Ihandle* ih, int* lin, int* col)
{
  NSTableView* tableView = cocoaTableGetTableView(ih);
  if (!tableView)
  {
    *lin = 0;
    *col = 0;
    return;
  }

  IcocoaTableData* table_data = ICOCOA_TABLE_DATA(ih);
  if (table_data && table_data->current_row > 0)
  {
    *lin = table_data->current_row;
    *col = table_data->current_col > 0 ? table_data->current_col : 1;
    return;
  }

  NSInteger selectedRow = [tableView selectedRow];
  *lin = (selectedRow >= 0) ? (int)selectedRow + 1 : 0;
  *col = (selectedRow >= 0) ? 1 : 0;
}

IUP_SDK_API int iupdrvTableIsLinSelected(Ihandle* ih, int lin)
{
  NSTableView* tableView = cocoaTableGetTableView(ih);
  if (!tableView || lin < 1 || lin > ih->data->num_lin)
    return 0;

  return [[tableView selectedRowIndexes] containsIndex:(NSUInteger)(lin - 1)] ? 1 : 0;
}

IUP_SDK_API void iupdrvTableSelectLin(Ihandle* ih, int lin, int select)
{
  NSTableView* tableView = cocoaTableGetTableView(ih);
  if (!tableView || lin < 1 || lin > ih->data->num_lin)
    return;

  if (select)
    [tableView selectRowIndexes:[NSIndexSet indexSetWithIndex:(NSUInteger)(lin - 1)] byExtendingSelection:YES];
  else
    [tableView deselectRow:(NSInteger)(lin - 1)];
}

IUP_SDK_API int* iupdrvTableGetSelectedLins(Ihandle* ih, int* count)
{
  NSTableView* tableView = cocoaTableGetTableView(ih);
  *count = 0;

  if (!tableView)
    return NULL;

  NSIndexSet* rows = [tableView selectedRowIndexes];
  NSUInteger total = [rows count];
  if (total == 0)
    return NULL;

  int* lins = (int*)malloc(sizeof(int) * total);
  __block int i = 0;

  [rows enumerateIndexesUsingBlock:^(NSUInteger index, BOOL* stop) {
    (void)stop;
    lins[i++] = (int)index + 1;
  }];

  *count = i;
  return lins;
}

/* ========================================================================= */
/* Driver Functions - Scrolling & Display                                   */
/* ========================================================================= */

IUP_SDK_API void iupdrvTableScrollToCell(Ihandle* ih, int lin, int col)
{
  NSTableView* tableView = cocoaTableGetTableView(ih);
  if (!tableView)
    return;

  if (lin < 1 || lin > ih->data->num_lin || col < 1 || col > ih->data->num_col)
    return;

  int row = lin - 1;
  int column = col - 1;

  if (iupAttribGet(ih, "_IUPCOCOA_TABLE_LAIDOUT"))
  {
    [tableView scrollRowToVisible:row];
    [tableView scrollColumnToVisible:column];
  }
  else
  {
    iupAttribSetStrf(ih, "_IUPCOCOA_TABLE_SCROLLTO", "%d:%d", row, column);
    if (iupAttribGet(ih, "_IUPTABLE_IGNORE_SCROLL"))
      iupAttribSet(ih, "_IUPTABLE_SCROLL_PENDING", "1");
  }
}

static CGFloat cocoaTableTopInset(NSTableView* tableView)
{
#ifndef GNUSTEP
  NSClipView* clip = [[tableView enclosingScrollView] contentView];
  if (clip)
    return [clip contentInsets].top;
#endif
  (void)tableView;
  return 0;
}

static void cocoaTableApplyOrigin(NSTableView* tableView, int lin, int col)
{
  NSPoint origin = [tableView visibleRect].origin;
  if (lin > 0 && lin <= [tableView numberOfRows])
    origin.y = [tableView rectOfRow:lin - 1].origin.y - cocoaTableTopInset(tableView);
  if (col > 0 && col <= [tableView numberOfColumns])
    origin.x = [tableView rectOfColumn:col - 1].origin.x;
  [tableView scrollPoint:origin];
}

IUP_SDK_API void iupdrvTableGetOrigin(Ihandle* ih, int* lin, int* col)
{
  NSTableView* tableView = cocoaTableGetTableView(ih);
  NSPoint origin;
  NSInteger row, column;

  *lin = 0;
  *col = 0;
  if (!tableView || [tableView numberOfRows] < 1 || [tableView numberOfColumns] < 1)
    return;

  origin = [tableView visibleRect].origin;
  origin.y += cocoaTableTopInset(tableView);
  row = [tableView rowAtPoint:origin];
  column = [tableView columnAtPoint:origin];
  *lin = row >= 0 ? (int)row + 1 : 1;
  *col = column >= 0 ? (int)column + 1 : 1;
}

IUP_SDK_API void iupdrvTableSetOrigin(Ihandle* ih, int lin, int col)
{
  NSTableView* tableView = cocoaTableGetTableView(ih);
  if (!tableView)
    return;

  if (iupAttribGet(ih, "_IUPCOCOA_TABLE_LAIDOUT"))
    cocoaTableApplyOrigin(tableView, lin, col);
  else
  {
    iupAttribSetStrf(ih, "_IUPCOCOA_TABLE_ORIGIN", "%d:%d", lin, col);
    if (iupAttribGet(ih, "_IUPTABLE_IGNORE_SCROLL"))
      iupAttribSet(ih, "_IUPTABLE_SCROLL_PENDING", "1");
  }
}

IUP_SDK_API void iupdrvTableRedraw(Ihandle* ih)
{
  NSTableView* tableView = cocoaTableGetTableView(ih);
  if (tableView)
  {
    NSRange visible = [tableView rowsInRect:[tableView visibleRect]];
    if ([tableView numberOfRows] != ih->data->num_lin || visible.length == 0)
      [tableView reloadData];
    else
      [tableView reloadDataForRowIndexes:[NSIndexSet indexSetWithIndexesInRange:visible]
                           columnIndexes:[NSIndexSet indexSetWithIndexesInRange:NSMakeRange(0, [tableView numberOfColumns])]];
  }
  cocoaTableQueueAutoSize(ih);
}

IUP_SDK_API void iupdrvTableUpdateCellStyle(Ihandle* ih, int lin, int col)
{
  NSTableView* tableView = cocoaTableGetTableView(ih);
  NSInteger first, last, row;
  (void)col;

  if (!tableView || lin > [tableView numberOfRows])
    return;

  if (lin <= 0)
    cocoaTableUpdateAlternatingRows(ih, tableView);

  first = (lin > 0) ? lin - 1 : 0;
  last = (lin > 0) ? lin - 1 : [tableView numberOfRows] - 1;
  if (last < first)
    return;

  [tableView reloadDataForRowIndexes:[NSIndexSet indexSetWithIndexesInRange:NSMakeRange(first, last - first + 1)]
                       columnIndexes:[NSIndexSet indexSetWithIndexesInRange:NSMakeRange(0, [tableView numberOfColumns])]];

  for (row = first; row <= last; row++)
  {
    NSTableRowView* rowView = [tableView rowViewAtRow:row makeIfNecessary:NO];
    if ([rowView isKindOfClass:[IupCocoaTableRowView class]])
    {
      [(IupCocoaTableRowView*)rowView setCustomBackgroundColor:cocoaTableGetRowBackgroundColor(ih, (int)row)];
      [rowView setNeedsDisplay:YES];
    }
  }
}

IUP_SDK_API void iupdrvTableSetShowGrid(Ihandle* ih, int show)
{
  NSTableView* tableView = cocoaTableGetTableView(ih);
  if (!tableView)
    return;

  if (show)
    [tableView setGridStyleMask:(NSTableViewSolidVerticalGridLineMask | NSTableViewSolidHorizontalGridLineMask)];
  else
    [tableView setGridStyleMask:NSTableViewGridNone];

#ifdef GNUSTEP
  /* GNUstep -setGridStyleMask: is a no-op and _drawsGrid defaults to YES; drive directly. */
  [tableView setDrawsGrid:(show ? YES : NO)];
#endif
}

static int cocoa_table_row_height = -1;
static int cocoa_table_header_height = -1;

static void cocoaTableMeasureRowMetrics(Ihandle* ih)
{
  if (cocoa_table_row_height >= 0)
    return;

  NSTableView* temp_table = [[NSTableView alloc] initWithFrame:NSMakeRect(0, 0, 200, 200)];

  NSTableColumn* column = [[NSTableColumn alloc] initWithIdentifier:@"test"];
  [column setWidth:100];
  [[column headerCell] setStringValue:@"Test"];
  [temp_table addTableColumn:column];

  cocoa_table_row_height = (int)[temp_table rowHeight];

  if (cocoa_table_row_height <= 0)
  {
    int charheight;
    iupdrvFontGetCharSize(ih, NULL, &charheight);
    cocoa_table_row_height = charheight + 4;
  }

  NSTableHeaderView* header = [temp_table headerView];
  if (header)
  {
    NSRect header_frame = [header frame];
    cocoa_table_header_height = (int)NSHeight(header_frame);

    if (cocoa_table_header_height <= 0)
    {
      NSSize header_size = [header intrinsicContentSize];
      cocoa_table_header_height = (int)header_size.height;
    }
  }

  if (cocoa_table_header_height <= 0)
  {
    int charheight;
    iupdrvFontGetCharSize(ih, NULL, &charheight);
    cocoa_table_header_height = charheight + 6;
  }

  [column release];
  [temp_table release];
}

IUP_SDK_API int iupdrvTableGetRowHeight(Ihandle* ih)
{
  NSTableView* table_view = cocoaTableGetTableView(ih);

  if (table_view)
  {
    CGFloat row_height = [table_view rowHeight];
    if (row_height > 0)
      return (int)row_height;
  }

  cocoaTableMeasureRowMetrics(ih);
  return cocoa_table_row_height;
}

IUP_SDK_API int iupdrvTableGetHeaderHeight(Ihandle* ih)
{
  NSTableView* table_view = cocoaTableGetTableView(ih);

  if (table_view)
  {
    NSTableHeaderView* header = [table_view headerView];
    if (header)
    {
      NSRect frame = [header frame];
      int height = (int)NSHeight(frame);
      if (height > 0)
        return height;
    }
  }

  cocoaTableMeasureRowMetrics(ih);
  return cocoa_table_header_height;
}

IUP_SDK_API void iupdrvTableAddBorders(Ihandle* ih, int* w, int* h)
{
  NSScrollView* scroll = cocoaTableGetScrollView(ih);
  int sb_size = iupdrvGetScrollbarSize();

  if (scroll)
  {
    NSRect frame = [scroll frame];
    NSSize content = [scroll contentSize];
    int border_x = (int)(NSWidth(frame) - content.width);
    int border_y = (int)(NSHeight(frame) - content.height);
#ifdef GNUSTEP
    /* the content size also excludes the header and an auto-shown horizontal scroller, both added by the core */
    {
      NSView* top_view = [[cocoaTableGetTableView(ih) headerView] superview];
      NSView* bottom_view = [scroll contentView];
      if (!top_view || [top_view superview] != scroll)
        top_view = [scroll contentView];
      if ([scroll hasHorizontalScroller])
        bottom_view = [scroll horizontalScroller];
      border_y = (int)(NSMinY([top_view frame]) + NSHeight(frame) - NSMaxY([bottom_view frame]));
    }
#endif

    if (border_x > 0 && border_y > 0)
    {
      *w += border_x;
      *h += border_y;
    }
    else
    {
      *w += sb_size + 2;
      *h += 2;
    }
  }
  else
  {
    *w += sb_size + 2;
    *h += 2;
  }

  int visiblecolumns = iupAttribGetInt(ih, "VISIBLECOLUMNS");
  if (visiblecolumns > 0 && ih->data->num_col > visiblecolumns)
    *h += sb_size;
}

static void cocoaTableUpdateDragDrop(Ihandle* ih)
{
  NSTableView* tableView = cocoaTableGetTableView(ih);
  if (!tableView) return;

  BOOL enable_internal_dnd = ih->data->show_dragdrop ? YES : NO;
  BOOL enable_drag_source = enable_internal_dnd || iupAttribGetBoolean(ih, "DRAGSOURCE");

  if (enable_drag_source)
  {
    NSDragOperation source_mask = NSDragOperationMove | NSDragOperationCopy;
    if (!enable_internal_dnd && !iupAttribGetBoolean(ih, "DRAGSOURCEMOVE"))
      source_mask = NSDragOperationCopy;
    [tableView setDraggingSourceOperationMask:source_mask forLocal:YES];
    [tableView setDraggingSourceOperationMask:NSDragOperationNone forLocal:NO];
    [tableView setVerticalMotionCanBeginDrag:YES];
  }
  else
  {
    [tableView setDraggingSourceOperationMask:NSDragOperationNone forLocal:YES];
    [tableView setDraggingSourceOperationMask:NSDragOperationNone forLocal:NO];
    [tableView setVerticalMotionCanBeginDrag:NO];
  }

  NSMutableArray* registered_types = [NSMutableArray array];
  if (enable_internal_dnd)
    [registered_types addObject:kIupTableRowPasteboardType];

  if (iupAttribGetBoolean(ih, "DROPTARGET"))
  {
    IupTargetDropAssociatedData* drop_data = cocoaTargetDropGetAssociatedData(ih);
    for (NSString* type_name in [drop_data dropRegisteredTypes])
      [registered_types addObject:type_name];
  }

  if (IupGetCallback(ih, "DROPFILES_CB"))
    [registered_types addObject:NSPasteboardTypeFileURL];

  if ([registered_types count] > 0)
    [tableView registerForDraggedTypes:registered_types];
  else
    [tableView unregisterDraggedTypes];
}

static int cocoaTableSetDragSourceAttrib(Ihandle* ih, const char* value)
{
  cocoaSourceDragSetDragSourceAttrib(ih, value);
  if (ih->handle)
    cocoaTableUpdateDragDrop(ih);
  return 1;
}

static int cocoaTableSetDropTargetAttrib(Ihandle* ih, const char* value)
{
  cocoaTargetDropSetDropTargetAttrib(ih, value);
  if (ih->handle)
    cocoaTableUpdateDragDrop(ih);
  return 1;
}

/* ========================================================================= */
/* Widget Creation - MapMethod                                               */
/* ========================================================================= */

static int cocoaTableMapMethod(Ihandle* ih)
{
  char* value;

  cocoaTableInitializeData(ih);

  value = iupAttribGet(ih, "VIRTUALMODE");
  IcocoaTableData* table_data = cocoaTableGetData(ih);
  if (iupStrBoolean(value))
    table_data->is_virtual_mode = YES;

  NSScrollView* scrollView = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 0, 100, 100)];
  [scrollView setHasVerticalScroller:YES];
  [scrollView setHasHorizontalScroller:NO];
  [scrollView setAutohidesScrollers:YES];
  [scrollView setBorderType:NSBezelBorder];

  IupCocoaTableView* tableView = [[IupCocoaTableView alloc] initWithIhandle:ih];

  IupNarrowTableHeaderView* headerView = [[IupNarrowTableHeaderView alloc] init];
#ifdef GNUSTEP
  /* GNUstep does not size a custom header view, and a zero height collapses the header clip view */
  [headerView setFrameSize:NSMakeSize(0, 22)];
#endif
  [tableView setHeaderView:headerView];
  [headerView release];

  [tableView setIntercellSpacing:NSMakeSize(0, 0)];
#ifdef GNUSTEP
  /* per-column widths would be overridden by autoresizesAllColumnsToFit */
  [tableView setDrawsGrid:NO];
#endif

  cocoaTableUpdateAlternatingRows(ih, tableView);

  [tableView setAllowsColumnReordering:(ih->data->allow_reorder ? YES : NO)];
  [tableView setAllowsColumnSelection:NO];

  char* selmode = iupAttribGetStr(ih, "SELECTIONMODE");
  if (!selmode)
    selmode = "SINGLE";  /* Default */

  if (iupStrEqualNoCase(selmode, "MULTIPLE"))
    [tableView setAllowsMultipleSelection:YES];
  else
    [tableView setAllowsMultipleSelection:NO];

  [tableView setColumnAutoresizingStyle:NSTableViewNoColumnAutoresizing];

  IupCocoaTableDataSource* dataSource = [[IupCocoaTableDataSource alloc] initWithIhandle:ih];
  IupCocoaTableDelegate* delegate = [[IupCocoaTableDelegate alloc] initWithIhandle:ih];

  [tableView setDataSource:dataSource];
  [tableView setDelegate:delegate];
  [tableView setDoubleAction:@selector(tableViewAction:)];
  [tableView setTarget:delegate];

  objc_setAssociatedObject(tableView, IUP_COCOA_TABLE_DATASOURCE_KEY, dataSource, OBJC_ASSOCIATION_RETAIN);
  objc_setAssociatedObject(tableView, IUP_COCOA_TABLE_DELEGATE_KEY, delegate, OBJC_ASSOCIATION_RETAIN);
  objc_setAssociatedObject(tableView, "_IUPCOCOA_IHANDLE", (void*)ih, OBJC_ASSOCIATION_ASSIGN);

  [dataSource release];
  [delegate release];

  [scrollView setDocumentView:tableView];
  [[scrollView contentView] setPostsBoundsChangedNotifications:YES];
  [[NSNotificationCenter defaultCenter] addObserver:delegate
                                           selector:@selector(clipViewBoundsDidChange:)
                                               name:NSViewBoundsDidChangeNotification
                                             object:[scrollView contentView]];
  [tableView release];

  /* Set handles BEFORE calling iupcocoaSetAssociatedViews */
  ih->handle = scrollView;
  iupAttribSet(ih, "_IUPCOCOA_TABLEVIEW", (char*)tableView);

  iupcocoaSetAssociatedViews(ih, tableView, scrollView);
  objc_setAssociatedObject(tableView, IHANDLE_ASSOCIATED_OBJ_KEY, (id)ih, OBJC_ASSOCIATION_ASSIGN);

  /* Set SHOWGRID - must be after tableView is stored in attribute */
  iupdrvTableSetShowGrid(ih, iupAttribGetBoolean(ih, "SHOWGRID"));

  if (ih->data->num_col > 0)
    iupdrvTableSetNumCol(ih, ih->data->num_col);

  if (ih->data->num_lin > 0)
    iupdrvTableSetNumLin(ih, ih->data->num_lin);

  iupcocoaAddToParent(ih);

  cocoaSourceDragCreateAssociatedData(ih, tableView, scrollView);
  cocoaTargetDropCreateAssociatedData(ih, tableView, scrollView);

  cocoaTableUpdateDragDrop(ih);

  return IUP_NOERROR;
}

static void cocoaTableUnMapMethod(Ihandle* ih)
{
  iupAttribSet(ih, "_IUPCOCOA_TABLE_LAIDOUT", NULL);
  iupAttribSet(ih, "_IUPCOCOA_TABLE_SCROLLTO", NULL);
  iupAttribSet(ih, "_IUPCOCOA_TABLE_ORIGIN", NULL);

  cocoaSourceDragDestroyAssociatedData(ih);
  cocoaTargetDropDestroyAssociatedData(ih);

  if (cocoaTableGetTableView(ih))
    objc_setAssociatedObject(cocoaTableGetTableView(ih), IHANDLE_ASSOCIATED_OBJ_KEY, nil, OBJC_ASSOCIATION_ASSIGN);

  cocoaTableFreeData(ih);

  iupcocoaSetAssociatedViews(ih, nil, nil);

  /* Manually destroy the scroll view - don't call base method which expects simple NSView */
  if (ih->handle)
  {
    NSScrollView* scroll_view = (NSScrollView*)ih->handle;
    NSTableView* tableView = [scroll_view documentView];
    if (tableView)
    {
      [tableView abortEditing];
      [[NSNotificationCenter defaultCenter] removeObserver:objc_getAssociatedObject(tableView, IUP_COCOA_TABLE_DELEGATE_KEY)
                                                      name:NSViewBoundsDidChangeNotification
                                                    object:[scroll_view contentView]];
      [tableView setTarget:nil];
      [tableView setDataSource:nil];
      [tableView setDelegate:nil];
      objc_setAssociatedObject(tableView, IUP_COCOA_TABLE_DATASOURCE_KEY, nil, OBJC_ASSOCIATION_RETAIN);
      objc_setAssociatedObject(tableView, IUP_COCOA_TABLE_DELEGATE_KEY, nil, OBJC_ASSOCIATION_RETAIN);
    }
    [scroll_view removeFromSuperview];
    [scroll_view release];
    ih->handle = NULL;
  }
}

static void cocoaTableLayoutUpdateMethod(Ihandle* ih)
{
  NSScrollView* scroll_view = (NSScrollView*)ih->handle;
  if (!scroll_view) return;

  NSView* parent_view = [scroll_view superview];
  if (!parent_view) return;

  int width = ih->currentwidth;
  int height = ih->currentheight;

  NSRect parent_bounds = [parent_view bounds];
  NSRect child_rect;

  if ([parent_view isFlipped])
  {
    child_rect = NSMakeRect(ih->x, ih->y, width, height);
  }
  else
  {
    child_rect = NSMakeRect(ih->x, parent_bounds.size.height - ih->y - height, width, height);
  }

  [scroll_view setFrame:child_rect];

  NSRect documentVisibleRect = [scroll_view documentVisibleRect];

  NSTableView* tableView = (NSTableView*)[scroll_view documentView];
  if (tableView && [tableView isKindOfClass:[NSTableView class]])
  {
    NSArray* columns = [tableView tableColumns];
    CGFloat total_width = 0;
    for (NSTableColumn* column in columns)
    {
      CGFloat col_width = [column width];
      total_width += col_width;
    }

    [scroll_view setHasHorizontalScroller:(total_width > documentVisibleRect.size.width)];

    NSRect newDocumentVisibleRect = [scroll_view documentVisibleRect];
    NSRect tableFrame = [tableView frame];
    CGFloat columns_right = [columns count] > 0 ? NSMaxX([tableView rectOfColumn:(NSInteger)[columns count] - 1]) : 0;
    tableFrame.size.width = MAX(newDocumentVisibleRect.size.width, columns_right);
    [tableView setFrame:tableFrame];

    int scroll_row, scroll_col;
    if (iupStrToIntInt(iupAttribGet(ih, "_IUPCOCOA_TABLE_SCROLLTO"), &scroll_row, &scroll_col, ':') == 2)
    {
      [tableView scrollRowToVisible:scroll_row];
      [tableView scrollColumnToVisible:scroll_col];
    }
    if (iupStrToIntInt(iupAttribGet(ih, "_IUPCOCOA_TABLE_ORIGIN"), &scroll_row, &scroll_col, ':') == 2)
      cocoaTableApplyOrigin(tableView, scroll_row, scroll_col);
    iupAttribSet(ih, "_IUPCOCOA_TABLE_SCROLLTO", NULL);
    iupAttribSet(ih, "_IUPCOCOA_TABLE_ORIGIN", NULL);
    iupAttribSet(ih, "_IUPCOCOA_TABLE_LAIDOUT", "1");
    if (iupAttribGet(ih, "_IUPTABLE_SCROLL_PENDING"))
      iupTableScrollDone(ih);
  }

  iupcocoaUpdateTip(ih);
}

/* ========================================================================= */
/* Class Registration                                                        */
/* ========================================================================= */

static int cocoaTableSetActiveAttrib(Ihandle* ih, const char* value)
{
  iupBaseSetActiveAttrib(ih, value);

  NSScrollView* scrollView = cocoaTableGetScrollView(ih);
  if (scrollView)
    [scrollView setAlphaValue:iupStrBoolean(value) ? 1.0 : 0.5];

  return 1;
}

IUP_SDK_API void iupdrvTableInitClass(Iclass* ic)
{
  /* Driver Dependent Class methods */
  ic->Map = cocoaTableMapMethod;
  ic->UnMap = cocoaTableUnMapMethod;
  ic->LayoutUpdate = cocoaTableLayoutUpdateMethod;

  iupClassRegisterAttribute(ic, "FOCUSFEEDBACK", NULL, NULL, IUPAF_SAMEASSYSTEM, "YES", IUPAF_NO_INHERIT);

  iupClassRegisterReplaceAttribFunc(ic, "SORTABLE", NULL, cocoaTableSetSortableAttrib);
  iupClassRegisterReplaceAttribFunc(ic, "ALLOWREORDER", NULL, cocoaTableSetReorderAttrib);
  iupClassRegisterReplaceAttribFunc(ic, "USERRESIZE", NULL, cocoaTableSetUserResizeAttrib);
  iupClassRegisterReplaceAttribFunc(ic, "ACTIVE", NULL, cocoaTableSetActiveAttrib);
  iupClassRegisterReplaceAttribFunc(ic, "DRAGSOURCE", NULL, cocoaTableSetDragSourceAttrib);
  iupClassRegisterReplaceAttribFunc(ic, "DROPTARGET", NULL, cocoaTableSetDropTargetAttrib);
}
