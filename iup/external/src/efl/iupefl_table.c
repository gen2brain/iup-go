/** \file
 * \brief IupTable control
 *
 * See Copyright Notice in "iup.h"
 */

#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "iup.h"
#include "iupcbs.h"

#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_drv.h"
#include "iup_drvfont.h"
#include "iup_drvinfo.h"
#include "iup_table.h"
#include "iup_image.h"
#include "iup_key.h"
#include "iup_focus.h"

#include "iupefl_drv.h"


typedef struct _IeflTableData
{
  Evas_Object* box;
  Evas_Object* header_scroller;
  Evas_Object* header_table;
  Evas_Object* scroller;       /* elm_scroller - main scrollable container (normal mode) */
  Evas_Object* table;          /* elm_table - grid layout (normal mode) */
  Evas_Object* top_spacer;     /* Spacer above visible cells (virtual mode) */
  Evas_Object* bottom_spacer;  /* Spacer below visible cells (virtual mode) */
  Evas_Object** header_labels;
  Evas_Object** header_bgs;    /* Background rectangles for headers (drive column width) */
  Evas_Object** cell_labels;   /* 2D array (flattened): [(lin-1) * num_col + (col-1)] */
  Evas_Object** cell_bgs;
  Evas_Object** cell_images;   /* Image widgets per cell (only when show_image) */
  Evas_Object** cell_containers; /* Box containers per cell (only when show_image, packed into table) */
  int focus_cell_lin;          /* Currently focus-painted cell (1-based, 0 = none) */
  int focus_cell_col;
  int header_height;
  int row_height;
  int* col_widths;
  int alloc_num_col;           /* Allocated size of header_labels and col_widths */
  int alloc_num_lin;           /* Allocated rows for cell_labels/cell_bgs */
  int selected_lin;            /* Currently selected row (1-based, 0 = none) */
  int selected_col;            /* Currently selected column (1-based, 0 = none) */
  char* row_selected;          /* [num_lin] selection flags */
  int row_selected_size;       /* Allocated size of row_selected */
  int anchor_row;              /* Shift-click range anchor (1-based, 0 = none) */
  int is_virtual;              /* 1 if VIRTUALMODE=YES */
  int has_focus;
  unsigned char sel_r, sel_g, sel_b;
  int editing_lin;             /* Row being edited (1-based, 0 = not editing) */
  int editing_col;             /* Column being edited (1-based, 0 = not editing) */
  char* original_value;        /* Value before editing started (for cancel) */
  int first_visible_row;       /* First visible row (1-based) in virtual mode */
  int visible_row_count;
  Ecore_Job* scroll_job;
  Ecore_Job* colsync_job;
  int sort_column;             /* Currently sorted column (1-based, 0=none) */
  int sort_ascending;          /* 1=ascending, 0=descending */
} IeflTableData;

#define IEFL_TABLE_DATA(ih) ((IeflTableData*)((ih)->data->native_data))

#define DEFAULT_COL_WIDTH 80
#define DEFAULT_ROW_HEIGHT 24
#define DEFAULT_HEADER_HEIGHT 28
#define CELL_PADDING 4
#define RESIZE_ZONE 5
#define MIN_COL_WIDTH 20

static void eflTableUpdateVisibleRows(Ihandle* ih, int force);
static void eflTableRebuildVirtualCells(Ihandle* ih);
static void eflTableUpdateSortIndicators(Ihandle* ih);
static void eflTableSortRows(Ihandle* ih, int col, int ascending);
static void eflTableRefreshCells(Ihandle* ih);
static void eflTableRefreshHeaders(Ihandle* ih);
static void eflTableDoSort(Ihandle* ih, int col);
static int eflTableFindTargetColumn(Ihandle* ih, int x);
static void eflTableMoveColumn(Ihandle* ih, int from_col, int to_col, int attribs);
static void eflTableSyncColumnsJob(void* cb_data);
static void eflTableUpdateDragIndicator(Ihandle* ih, int target);
static void eflTableHideDragIndicator(Ihandle* ih);
static void eflTableDragPointerMove(void* cb_data, const Efl_Event* ev);
static void eflTableDragPointerUp(void* cb_data, const Efl_Event* ev);
static int eflTableIsNearColumnBorder(Ihandle* ih, int x);
static int eflTableFindTargetRow(Ihandle* ih, int y);
static void eflTableMoveRow(Ihandle* ih, int from, int to, int attribs);
static void eflTableUpdateRowDragIndicator(Ihandle* ih, int target);
static void eflTableHideRowDragIndicator(Ihandle* ih);
static void eflTableRowDragPointerMove(void* cb_data, const Efl_Event* ev);
static void eflTableRowDragPointerUp(void* cb_data, const Efl_Event* ev);

/* ========================================================================= */
/* Helper Functions                                                          */
/* ========================================================================= */

static int eflTableColHasExplicitWidth(Ihandle* ih, int col)
{
  char name[50];

  snprintf(name, sizeof(name), "RASTERWIDTH%d", col);
  if (iupAttribGet(ih, name))
    return 1;

  snprintf(name, sizeof(name), "WIDTH%d", col);
  if (iupAttribGet(ih, name))
    return 1;

  return 0;
}

static int eflTableGetColumnAlignment(Ihandle* ih, int col)
{
  char name[50];
  char* value;

  snprintf(name, sizeof(name), "ALIGNMENT%d", col);
  value = iupAttribGet(ih, name);

  if (value)
  {
    if (iupStrEqualNoCase(value, "ARIGHT"))
      return 1;
    else if (iupStrEqualNoCase(value, "ACENTER"))
      return 0;
  }

  return -1;  /* ALEFT (default) */
}

static void eflTableGetCellBgColor(Ihandle* ih, int lin, int col, unsigned char* r, unsigned char* g, unsigned char* b)
{
  char* bgcolor = NULL;

  if (lin > 0 && col > 0 && iupTableCellsIsSelected(ih, lin, col) && iupStrToRGB(iupTableCellsBgColor(), r, g, b))
    return;

  if (lin > 0 && col > 0)
    bgcolor = iupTableGetCellBgColor(ih, lin, col);
  else if (col > 0)
    bgcolor = iupAttribGetId2(ih, "BGCOLOR", 0, col);
  else if (lin > 0)
    bgcolor = iupAttribGetId2(ih, "BGCOLOR", lin, 0);

  if (!bgcolor && lin > 0)
    bgcolor = iupTableGetAlternateColor(ih, lin);

  if (!bgcolor)
    bgcolor = iupAttribGetStr(ih, "BGCOLOR");

  if (bgcolor && iupStrToRGB(bgcolor, r, g, b))
    return;

  *r = 255; *g = 255; *b = 255;
}

static char* eflTableGetCellFont(Ihandle* ih, int lin, int col)
{
  char* font = NULL;

  if (lin > 0 && col > 0)
    font = iupAttribGetId2(ih, "FONT", lin, col);

  if (!font && col > 0)
    font = iupAttribGetId2(ih, "FONT", 0, col);

  if (!font && lin > 0)
    font = iupAttribGetId2(ih, "FONT", lin, 0);

  if (!font)
    font = iupAttribGetStr(ih, "FONT");

  return font;
}

static void eflTableGetCellFgColor(Ihandle* ih, int lin, int col, unsigned char* r, unsigned char* g, unsigned char* b)
{
  char* fgcolor = NULL;

  if (lin > 0 && col > 0 && iupTableCellsIsSelected(ih, lin, col) && iupStrToRGB(iupTableCellsFgColor(), r, g, b))
    return;

  if (lin > 0 && col > 0)
    fgcolor = iupTableGetCellFgColor(ih, lin, col);
  else if (col > 0)
    fgcolor = iupAttribGetId2(ih, "FGCOLOR", 0, col);
  else if (lin > 0)
    fgcolor = iupAttribGetId2(ih, "FGCOLOR", lin, 0);

  if (!fgcolor)
    fgcolor = iupAttribGetStr(ih, "FGCOLOR");

  if (fgcolor && iupStrToRGB(fgcolor, r, g, b))
    return;

  *r = 0; *g = 0; *b = 0;
}

static int eflTablePoolRow(IeflTableData* data, int lin)
{
  int pool_lin = data->is_virtual ? (lin - data->first_visible_row + 1) : lin;
  if (pool_lin < 1 || pool_lin > data->alloc_num_lin)
    return -1;
  return pool_lin;
}

static char* eflTableSelection(Ihandle* ih)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);

  if (ih->data->num_lin <= 0)
    return NULL;

  if (data->row_selected_size < ih->data->num_lin)
  {
    data->row_selected = (char*)realloc(data->row_selected, ih->data->num_lin);
    memset(data->row_selected + data->row_selected_size, 0, ih->data->num_lin - data->row_selected_size);
    data->row_selected_size = ih->data->num_lin;
  }

  return data->row_selected;
}

static int eflTableRowSelected(Ihandle* ih, int lin)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);

  if (!data->row_selected || lin < 1 || lin > data->row_selected_size)
    return 0;

  return data->row_selected[lin - 1];
}

static void eflTableSelectRow(Ihandle* ih, int lin, int select, int exclusive)
{
  char* sel = eflTableSelection(ih);

  if (!sel || lin < 1 || lin > ih->data->num_lin)
    return;

  if (exclusive)
    memset(sel, 0, ih->data->num_lin);

  sel[lin - 1] = (char)(select ? 1 : 0);
}

static void eflTableSelectRange(Ihandle* ih, int from, int to)
{
  char* sel = eflTableSelection(ih);
  int lin;

  if (!sel)
    return;

  if (from > to)
  {
    lin = from;
    from = to;
    to = lin;
  }

  memset(sel, 0, ih->data->num_lin);

  for (lin = from; lin <= to; lin++)
  {
    if (lin >= 1 && lin <= ih->data->num_lin)
      sel[lin - 1] = 1;
  }
}

static void eflTableSetCellBgColor(Ihandle* ih, int lin, int col)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  int num_col = ih->data->num_col;
  int pool_lin, idx;
  Evas_Object* cell_bg;
  unsigned char r, g, b;
  int a;

  if (!data || !data->cell_bgs)
    return;
  if (col < 1 || col > num_col)
    return;
  pool_lin = eflTablePoolRow(data, lin);
  if (pool_lin < 1)
    return;

  idx = (pool_lin - 1) * num_col + (col - 1);
  cell_bg = data->cell_bgs[idx];
  if (!cell_bg)
    return;

  if (eflTableRowSelected(ih, lin))
  {
    r = data->sel_r; g = data->sel_g; b = data->sel_b; a = 200;
  }
  else
  {
    eflTableGetCellBgColor(ih, lin, col, &r, &g, &b);
    a = 255;
  }

  if (iupAttribGetBoolean(ih, "FOCUSFEEDBACK") &&
      lin == data->selected_lin && col == data->selected_col)
  {
    int factor = data->has_focus ? (255 - 80) : (255 - 30);
    r = (unsigned char)(r * factor / 255);
    g = (unsigned char)(g * factor / 255);
    b = (unsigned char)(b * factor / 255);
  }

  efl_gfx_color_set(cell_bg, r, g, b, a);
}

static void eflTableUpdateFocusCell(Ihandle* ih)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);

  if (!data || !data->cell_bgs)
    return;

  if ((data->focus_cell_lin != data->selected_lin || data->focus_cell_col != data->selected_col)
      && data->focus_cell_lin >= 1 && data->focus_cell_col >= 1)
    eflTableSetCellBgColor(ih, data->focus_cell_lin, data->focus_cell_col);

  if (data->selected_lin >= 1 && data->selected_col >= 1)
    eflTableSetCellBgColor(ih, data->selected_lin, data->selected_col);

  data->focus_cell_lin = data->selected_lin;
  data->focus_cell_col = data->selected_col;
}

static char* eflTableGetCellText(Ihandle* ih, int lin, int col)
{
  char name[50];
  char* value;
  sIFnii value_cb;

  value_cb = (sIFnii)IupGetCallback(ih, "VALUE_CB");
  if (value_cb)
  {
    value = value_cb(ih, lin, col);
    if (value)
    {
      return value;
    }
  }

  snprintf(name, sizeof(name), "CELLVALUE%d:%d", lin, col);
  value = iupAttribGet(ih, name);
  return value;
}

static char* eflTableGetCellImageName(Ihandle* ih, int lin, int col)
{
  char* image_name;

  image_name = iupAttribGetId2(ih, "_IUPEFL_CELLIMAGE", lin, col);
  if (image_name)
    return image_name;

  return iupTableGetCellImageCb(ih, lin, col);
}

static void eflTableUpdateCellImage(Ihandle* ih, Evas_Object* image_widget, const char* image_name)
{
  if (!image_widget)
    return;

  if (!image_name || !image_name[0])
  {
    efl_gfx_entity_visible_set(image_widget, EINA_FALSE);
    return;
  }

  if (iupeflImageUpdateImage(image_widget, image_name, ih, 0))
  {
    if (ih->data->fit_image)
    {
      int img_w, img_h, charheight;
      int available_height;

      iupImageGetInfo(image_name, &img_w, &img_h, NULL);
      iupdrvFontGetCharSize(ih, NULL, &charheight);
      available_height = charheight;

      if (img_h > available_height && available_height > 0)
      {
        int scaled_w = (img_w * available_height) / img_h;
        int scaled_h = available_height;

        evas_object_image_filled_set(image_widget, EINA_TRUE);
        efl_gfx_hint_size_min_set(image_widget, EINA_SIZE2D(scaled_w, scaled_h));
        efl_gfx_hint_size_max_set(image_widget, EINA_SIZE2D(scaled_w, scaled_h));
      }
    }

    efl_gfx_entity_visible_set(image_widget, EINA_TRUE);
  }
  else
    efl_gfx_entity_visible_set(image_widget, EINA_FALSE);
}

static char* eflTableGetHeaderText(Ihandle* ih, int col);

static int eflTableCalculateColumnWidth(Ihandle* ih, int col)
{
  int max_width = 0;
  int max_rows_to_check;
  int title_width;
  int image_extra = 0;
  int lin;
  char* title;
  char* value;

  max_rows_to_check = (ih->data->num_lin > 100) ? 100 : ih->data->num_lin;

  title = eflTableGetHeaderText(ih, col);
  if (title)
  {
    title_width = iupdrvFontGetStringWidth(ih, title);
    title_width += 20;
    if (title_width > max_width)
      max_width = title_width;
  }

  if (ih->data->show_image)
  {
    int charheight;
    iupdrvFontGetCharSize(ih, NULL, &charheight);
    image_extra = charheight + 4;
  }

  for (lin = 1; lin <= max_rows_to_check; lin++)
  {
    int cell_width;

    value = eflTableGetCellText(ih, lin, col);
    if (value && value[0])
      cell_width = iupdrvFontGetStringWidth(ih, value);
    else
      cell_width = 0;

    cell_width += 16;

    if (ih->data->show_image)
    {
      char* image_name = eflTableGetCellImageName(ih, lin, col);
      if (image_name)
        cell_width += image_extra;
    }

    if (cell_width > max_width)
      max_width = cell_width;
  }

  if (max_width < 50)
    max_width = 50;

  return max_width;
}

static char* eflTableGetHeaderText(Ihandle* ih, int col)
{
  char name[50];
  char* title;

  snprintf(name, sizeof(name), "COLTITLE%d", col);
  title = iupAttribGet(ih, name);
  if (!title)
  {
    snprintf(name, sizeof(name), "%d:0", col);
    title = iupAttribGet(ih, name);
  }
  if (!title)
  {
    snprintf(name, sizeof(name), "TITLE%d", col);
    title = iupAttribGet(ih, name);
  }
  return title;
}

static void eflTableSwapRows(Ihandle* ih, int lin1, int lin2)
{
  int col;
  int num_col = ih->data->num_col;

  for (col = 1; col <= num_col; col++)
  {
    char name1[50];
    char name2[50];
    char* val1;
    char* val2;
    char* temp;

    snprintf(name1, sizeof(name1), "CELLVALUE%d:%d", lin1, col);
    snprintf(name2, sizeof(name2), "CELLVALUE%d:%d", lin2, col);
    val1 = iupAttribGet(ih, name1);
    val2 = iupAttribGet(ih, name2);

    temp = val1 ? iupStrDup(val1) : NULL;

    if (val2)
      iupAttribSetStr(ih, name1, val2);
    else
      iupAttribSet(ih, name1, NULL);

    if (temp)
    {
      iupAttribSetStr(ih, name2, temp);
      free(temp);
    }
    else
      iupAttribSet(ih, name2, NULL);

    if (ih->data->show_image)
    {
      val1 = iupAttribGetId2(ih, "_IUPEFL_CELLIMAGE", lin1, col);
      val2 = iupAttribGetId2(ih, "_IUPEFL_CELLIMAGE", lin2, col);

      temp = val1 ? iupStrDup(val1) : NULL;

      if (val2)
        iupAttribSetStrId2(ih, "_IUPEFL_CELLIMAGE", lin1, col, val2);
      else
        iupAttribSetId2(ih, "_IUPEFL_CELLIMAGE", lin1, col, NULL);

      if (temp)
      {
        iupAttribSetStrId2(ih, "_IUPEFL_CELLIMAGE", lin2, col, temp);
        free(temp);
      }
      else
        iupAttribSetId2(ih, "_IUPEFL_CELLIMAGE", lin2, col, NULL);
    }
  }
}

static void eflTableApplyCellText(Ihandle* ih, Evas_Object* txt, int lin, int col, const char* text, int is_header)
{
  int align = eflTableGetColumnAlignment(ih, col);
  double halign = (align == 1) ? 1.0 : (align == 0) ? 0.5 : 0.0;
  unsigned char fg_r, fg_g, fg_b;
  char* font;

  efl_text_horizontal_align_set(txt, halign);

  eflTableGetCellFgColor(ih, lin, col, &fg_r, &fg_g, &fg_b);
  efl_text_color_set(txt, fg_r, fg_g, fg_b, 255);

  font = eflTableGetCellFont(ih, lin, col);
  if (font && font[0])
  {
    char font_family[100] = "Sans";
    int font_size = 10, is_bold = 0, is_italic = 0;
    const char* p = strchr(font, ',');

    if (p)
    {
      int len = (int)(p - font);
      if (len > 0 && len < 100) iupStrCopyN(font_family, len + 1, font);
      p++;
      while (*p)
      {
        while (*p == ' ') p++;
        if (strncasecmp(p, "Bold", 4) == 0) { is_bold = 1; p += 4; }
        else if (strncasecmp(p, "Italic", 6) == 0) { is_italic = 1; p += 6; }
        else if ((*p >= '0' && *p <= '9') || (*p == '-' && p[1] >= '0' && p[1] <= '9')) { font_size = 0; iupStrToInt(p, &font_size); p++; while (*p >= '0' && *p <= '9') p++; }
        else p++;
      }
    }
    else if (sscanf(font, "%99s %d", font_family, &font_size) < 2)
      iupStrCopyN(font_family, sizeof(font_family), font);

    efl_text_font_family_set(txt, font_family);
    efl_text_font_size_set(txt, iupeflFontSizeToNative(font_size));
    efl_text_font_weight_set(txt, (is_header || is_bold) ? EFL_TEXT_FONT_WEIGHT_BOLD : EFL_TEXT_FONT_WEIGHT_NORMAL);
    efl_text_font_slant_set(txt, is_italic ? EFL_TEXT_FONT_SLANT_ITALIC : EFL_TEXT_FONT_SLANT_NORMAL);
  }
  else
    efl_text_font_weight_set(txt, is_header ? EFL_TEXT_FONT_WEIGHT_BOLD : EFL_TEXT_FONT_WEIGHT_NORMAL);

  efl_text_set(txt, text ? text : "");
}

static void eflTableUpdateCellLabel(Ihandle* ih, int lin, int col)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  int num_col = ih->data->num_col;
  int pool_lin, idx;
  char* text;
  Evas_Object* label;

  if (!data || !data->cell_labels)
    return;

  if (col < 1 || col > num_col)
    return;
  pool_lin = eflTablePoolRow(data, lin);
  if (pool_lin < 1)
    return;

  idx = (pool_lin - 1) * num_col + (col - 1);
  label = data->cell_labels[idx];

  if (!label)
    return;

  text = eflTableGetCellText(ih, lin, col);
  eflTableApplyCellText(ih, label, lin, col, text, 0);

  eflTableSetCellBgColor(ih, lin, col);

  if (ih->data->show_image && data->cell_images)
  {
    Evas_Object* image_widget = data->cell_images[idx];
    char* image_name = eflTableGetCellImageName(ih, lin, col);
    eflTableUpdateCellImage(ih, image_widget, image_name);
  }
}

static void eflTableRefreshCells(Ihandle* ih)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  int lin, col;
  int num_lin = ih->data->num_lin;
  int num_col = ih->data->num_col;

  if (!data || !data->cell_labels)
    return;

  for (lin = 1; lin <= num_lin; lin++)
  {
    for (col = 1; col <= num_col; col++)
    {
      eflTableUpdateCellLabel(ih, lin, col);
    }

    if (!data->is_virtual && data->table)
    {
      Evas_Object* dummy = elm_table_child_get(data->table, num_col, lin);
      if (dummy)
      {
        unsigned char r, g, b;
        eflTableGetCellBgColor(ih, lin, num_col + 1, &r, &g, &b);
        efl_gfx_color_set(dummy, r, g, b, 255);
      }
    }
  }
}

static void eflTableSortRows(Ihandle* ih, int col, int ascending)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  int num_lin = ih->data->num_lin;
  int i, j;
  int swapped;
  int* order;
  int* new_pos;

  if (num_lin <= 1)
    return;

  order = (int*)malloc(num_lin * sizeof(int));
  new_pos = (int*)malloc((num_lin + 1) * sizeof(int));
  for (i = 0; i < num_lin; i++)
    order[i] = i + 1;

  for (i = 0; i < num_lin - 1; i++)
  {
    swapped = 0;
    for (j = 0; j < num_lin - i - 1; j++)
    {
      char* val1 = eflTableGetCellText(ih, j + 1, col);
      char* val2 = eflTableGetCellText(ih, j + 2, col);
      int cmp = iupStrCompare(val1, val2, 0, 1);
      int should_swap = ascending ? (cmp > 0) : (cmp < 0);

      if (should_swap)
      {
        int temp = order[j];
        eflTableSwapRows(ih, j + 1, j + 2);
        order[j] = order[j + 1];
        order[j + 1] = temp;
        swapped = 1;
      }
    }
    if (!swapped)
      break;
  }

  for (i = 0; i < num_lin; i++)
    new_pos[order[i]] = i + 1;

  if (data)
  {
    if (data->row_selected)
    {
      char* sel = eflTableSelection(ih);
      char* old = (char*)malloc(num_lin);
      memcpy(old, sel, num_lin);
      for (i = 0; i < num_lin; i++)
        sel[i] = old[order[i] - 1];
      free(old);
    }
    if (data->selected_lin > 0 && data->selected_lin <= num_lin)
      data->selected_lin = new_pos[data->selected_lin];
    if (data->anchor_row > 0 && data->anchor_row <= num_lin)
      data->anchor_row = new_pos[data->anchor_row];
  }

  iupTableSortLinAttribs(ih, order);
  free(order);
  free(new_pos);

  eflTableRefreshCells(ih);
  eflTableUpdateFocusCell(ih);
}

static void eflTableUpdateSortIndicators(Ihandle* ih)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  int col;
  int num_col = ih->data->num_col;

  if (!data || !data->header_labels)
    return;

  for (col = 0; col < num_col; col++)
  {
    Evas_Object* label = data->header_labels[col];
    char* original_title;
    char markup[512];

    if (!label)
      continue;

    original_title = eflTableGetHeaderText(ih, col + 1);

    if (col + 1 == data->sort_column)
    {
      const char* arrow = data->sort_ascending ? " \xe2\x96\xb2" : " \xe2\x96\xbc";
      snprintf(markup, sizeof(markup), "%s%s", original_title ? original_title : "", arrow);
      efl_text_set(label, markup);
    }
    else
      efl_text_set(label, original_title ? original_title : "");
  }
}

static void eflTableRefreshHeaders(Ihandle* ih)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  int col;
  int num_col = ih->data->num_col;

  if (!data || !data->header_labels)
    return;

  for (col = 0; col < num_col; col++)
  {
    Evas_Object* label = data->header_labels[col];
    if (label)
    {
      char* title = eflTableGetHeaderText(ih, col + 1);
      eflTableApplyCellText(ih, label, 0, col + 1, title, 1);
    }

    if (data->header_bgs && data->header_bgs[col])
    {
      unsigned char r, g, b;
      eflTableGetCellBgColor(ih, 0, col + 1, &r, &g, &b);
      efl_gfx_color_set(data->header_bgs[col], r, g, b, 255);
    }
  }

  eflTableUpdateSortIndicators(ih);
}

static void eflTableDoSort(Ihandle* ih, int col)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  IFni cb;

  if (!ih->data->sortable)
    return;

  int ascending = (col == data->sort_column) ? !data->sort_ascending : 1;

  cb = (IFni)IupGetCallback(ih, "SORT_CB");
  if (cb && cb(ih, col) == IUP_IGNORE)
    return;

  data->sort_column = col;
  data->sort_ascending = ascending;

  eflTableUpdateSortIndicators(ih);

  if (!data->is_virtual)
    eflTableSortRows(ih, col, data->sort_ascending);
}

static int eflTableFindTargetColumn(Ihandle* ih, int x)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  int num_col = ih->data->num_col;
  int col;

  if (!data || !data->header_labels)
    return -1;

  for (col = 0; col < num_col; col++)
  {
    Evas_Object* label = data->header_labels[col];
    if (label)
    {
      int lx, lw;
      int mid_x;
      {
        Eina_Rect geom = efl_gfx_entity_geometry_get(label);
        lx = geom.x; lw = geom.w;
      }
      mid_x = lx + lw / 2;
      if (x < mid_x)
        return col + 1;
    }
  }
  return num_col;
}

static int eflTableIsNearColumnBorder(Ihandle* ih, int x)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  int num_col = ih->data->num_col;
  int col;

  if (!data || !data->header_labels)
    return 0;

  for (col = 0; col < num_col; col++)
  {
    Evas_Object* label = data->header_labels[col];
    if (label)
    {
      Eina_Rect geom = efl_gfx_entity_geometry_get(label);
      int right_edge = geom.x + geom.w;
      if (abs(x - right_edge) <= RESIZE_ZONE)
        return col + 1;
    }
  }

  return 0;
}

static void eflTableShiftAttrib(Ihandle* ih, const char* fmt, int lin, int from_col, int to_col)
{
  char name[80], src[80];
  int step = (from_col < to_col) ? 1 : -1;
  int c;
  char* saved;

  snprintf(name, sizeof(name), fmt, lin, from_col);
  saved = iupStrDup(iupAttribGet(ih, name));

  for (c = from_col; c != to_col; c += step)
  {
    snprintf(src, sizeof(src), fmt, lin, c + step);
    snprintf(name, sizeof(name), fmt, lin, c);
    iupAttribSetStr(ih, name, iupAttribGet(ih, src));
  }

  snprintf(name, sizeof(name), fmt, lin, to_col);
  iupAttribSetStr(ih, name, saved);
  if (saved)
    free(saved);
}

static void eflTableMoveColumn(Ihandle* ih, int from_col, int to_col, int attribs)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  int lin;

  if (from_col == to_col)
    return;

  {
    int step = (from_col < to_col) ? 1 : -1;
    int c;
    char* title = iupStrDup(iupAttribGetId(ih, "COLTITLE", from_col));
    for (c = from_col; c != to_col; c += step)
      iupAttribSetStrId(ih, "COLTITLE", c, iupAttribGetId(ih, "COLTITLE", c + step));
    iupAttribSetStrId(ih, "COLTITLE", to_col, title);
    if (title)
      free(title);
  }

  for (lin = 1; lin <= ih->data->num_lin; lin++)
  {
    eflTableShiftAttrib(ih, "CELLVALUE%d:%d", lin, from_col, to_col);
    eflTableShiftAttrib(ih, "_IUPEFL_CELLIMAGE%d:%d", lin, from_col, to_col);
  }

  if (attribs)
    iupTableMoveColAttribs(ih, from_col, to_col);

  if (data)
  {
    if (data->col_widths)
    {
      int w = data->col_widths[from_col - 1];
      int step = (from_col < to_col) ? 1 : -1;
      int c;
      for (c = from_col - 1; c != to_col - 1; c += step)
        data->col_widths[c] = data->col_widths[c + step];
      data->col_widths[to_col - 1] = w;

      if (ih->handle && data->alloc_num_col == ih->data->num_col)
      {
        int first = from_col < to_col ? from_col : to_col;
        int last = from_col < to_col ? to_col : from_col;
        for (c = first; c <= last; c++)
          iupdrvTableSetColWidth(ih, c, data->col_widths[c - 1]);
        if (!data->colsync_job)
          data->colsync_job = ecore_job_add(eflTableSyncColumnsJob, ih);
      }
    }

    if (data->sort_column > 0)
      data->sort_column = iupTableMoveColPos(data->sort_column, from_col, to_col);
    if (data->selected_col > 0)
      data->selected_col = iupTableMoveColPos(data->selected_col, from_col, to_col);
    if (data->focus_cell_col > 0)
      data->focus_cell_col = iupTableMoveColPos(data->focus_cell_col, from_col, to_col);
  }
}

static Evas_Object* efl_table_drag_indicator = NULL;

static void eflTableHideDragIndicator(Ihandle* ih)
{
  (void)ih;
  if (efl_table_drag_indicator)
    efl_gfx_entity_visible_set(efl_table_drag_indicator, EINA_FALSE);
}

static void eflTableUpdateDragIndicator(Ihandle* ih, int target)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  int source = iupAttribGetInt(ih, "_IUPTABLE_DRAG_SOURCE");
  Evas_Object* label;
  int x, y, w, h;
  int indicator_x;

  if (!data || !data->header_labels || target < 1 || target > ih->data->num_col)
    return;

  if (target == source)
  {
    eflTableHideDragIndicator(ih);
    return;
  }

  label = data->header_labels[target - 1];
  if (!label)
    return;

  {
    Eina_Rect geom = efl_gfx_entity_geometry_get(label);
    x = geom.x; y = geom.y; w = geom.w; h = geom.h;
  }

  if (!efl_table_drag_indicator)
  {
    efl_table_drag_indicator = efl_add(EFL_CANVAS_RECTANGLE_CLASS, evas_object_evas_get(data->table));
    efl_gfx_color_set(efl_table_drag_indicator, 0, 120, 215, 255);
  }

  indicator_x = (source < target) ? x + w - 1 : x;
  efl_gfx_entity_position_set(efl_table_drag_indicator, EINA_POSITION2D(indicator_x, y));
  efl_gfx_entity_size_set(efl_table_drag_indicator, EINA_SIZE2D(2, h));
  efl_gfx_entity_visible_set(efl_table_drag_indicator, EINA_TRUE);
  efl_gfx_stack_raise_to_top(efl_table_drag_indicator);
}

static void eflTableDragPointerMove(void* cb_data, const Efl_Event* ev)
{
  Ihandle* ih = (Ihandle*)cb_data;
  Efl_Input_Pointer* pointer = ev->info;
  Eina_Position2D pointer_pos;
  int start_x, start_y;
  int target, old_target;
  int resize_col;

  pointer_pos = efl_input_pointer_position_get(pointer);

  resize_col = iupAttribGetInt(ih, "_IUPTABLE_RESIZE_COL");
  if (resize_col > 0)
  {
    int delta = pointer_pos.x - iupAttribGetInt(ih, "_IUPTABLE_RESIZE_START_X");
    int new_width = iupAttribGetInt(ih, "_IUPTABLE_RESIZE_START_WIDTH") + delta;
    if (new_width < MIN_COL_WIDTH)
      new_width = MIN_COL_WIDTH;
    iupdrvTableSetColWidth(ih, resize_col, new_width);
    return;
  }

  if (ih->data->user_resize && !iupAttribGet(ih, "_IUPTABLE_DRAG_SOURCE"))
  {
    int near_col = eflTableIsNearColumnBorder(ih, pointer_pos.x);
    efl_ui_widget_cursor_set(ev->object, near_col > 0 ? "sb_h_double_arrow" : NULL);
  }

  if (!iupAttribGet(ih, "_IUPTABLE_DRAG_SOURCE"))
    return;

  if (!iupAttribGetInt(ih, "_IUPTABLE_DRAGGING"))
  {
    start_x = iupAttribGetInt(ih, "_IUPTABLE_DRAG_START_X");
    start_y = iupAttribGetInt(ih, "_IUPTABLE_DRAG_START_Y");
    if (abs(pointer_pos.x - start_x) > 5 || abs(pointer_pos.y - start_y) > 5)
      iupAttribSetInt(ih, "_IUPTABLE_DRAGGING", 1);
    else
      return;
  }

  target = eflTableFindTargetColumn(ih, pointer_pos.x);
  if (target >= 1)
  {
    old_target = iupAttribGetInt(ih, "_IUPTABLE_DRAG_TARGET");
    if (target != old_target)
    {
      iupAttribSetInt(ih, "_IUPTABLE_DRAG_TARGET", target);
      eflTableUpdateDragIndicator(ih, target);
    }
  }
}

static void eflTableDragPointerUp(void* cb_data, const Efl_Event* ev)
{
  Ihandle* ih = (Ihandle*)cb_data;
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  int is_dragging;
  int source, target;
  int resize_col;

  (void)ev;

  resize_col = iupAttribGetInt(ih, "_IUPTABLE_RESIZE_COL");
  if (resize_col > 0)
  {
    char name[50];
    int final_width = data->col_widths[resize_col - 1];

    snprintf(name, sizeof(name), "RASTERWIDTH%d", resize_col);
    iupAttribSetInt(ih, name, final_width);

    iupAttribSet(ih, "_IUPTABLE_RESIZE_COL", NULL);
    iupAttribSet(ih, "_IUPTABLE_RESIZE_START_X", NULL);
    iupAttribSet(ih, "_IUPTABLE_RESIZE_START_WIDTH", NULL);

    if (data && data->header_labels)
    {
      int i;
      for (i = 0; i < ih->data->num_col; i++)
      {
        if (data->header_labels[i])
          efl_ui_widget_cursor_set(data->header_labels[i], NULL);
      }
    }
    return;
  }

  is_dragging = iupAttribGetInt(ih, "_IUPTABLE_DRAGGING");
  source = iupAttribGetInt(ih, "_IUPTABLE_DRAG_SOURCE");
  target = iupAttribGetInt(ih, "_IUPTABLE_DRAG_TARGET");

  iupAttribSet(ih, "_IUPTABLE_DRAGGING", NULL);
  iupAttribSet(ih, "_IUPTABLE_DRAG_SOURCE", NULL);
  iupAttribSet(ih, "_IUPTABLE_DRAG_TARGET", NULL);
  iupAttribSet(ih, "_IUPTABLE_DRAG_START_X", NULL);
  iupAttribSet(ih, "_IUPTABLE_DRAG_START_Y", NULL);

  eflTableHideDragIndicator(ih);

  if (is_dragging && source != target && source >= 1 && target >= 1)
  {
    IFnii cb = (IFnii)IupGetCallback(ih, "REORDER_CB");
    if (cb && cb(ih, source, target) == IUP_IGNORE)
      return;

    eflTableMoveColumn(ih, source, target, 1);

    if (data)
    {
      if (data->is_virtual)
        eflTableUpdateVisibleRows(ih, 1);
      else
        eflTableRefreshCells(ih);
    }

    eflTableRefreshHeaders(ih);
  }
  else if (!is_dragging && source >= 1)
  {
    eflTableDoSort(ih, source);
  }
}

/* ========================================================================= */
/* Row drag-reorder (SHOWDRAGDROP)                                           */
/* ========================================================================= */

static int eflTableFindTargetRow(Ihandle* ih, int y)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  int num_lin = ih->data->num_lin;
  int num_col = ih->data->num_col;
  int lin;

  if (!data || !data->cell_bgs || num_col < 1)
    return -1;

  for (lin = 1; lin <= num_lin; lin++)
  {
    Evas_Object* cell = data->cell_bgs[(lin - 1) * num_col];
    if (cell)
    {
      Eina_Rect geom = efl_gfx_entity_geometry_get(cell);
      if (y < geom.y + geom.h / 2)
        return lin - 1;
    }
  }
  return num_lin;
}

static int eflTableCellAt(Ihandle* ih, int x, int y, int* lin, int* col)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  int num_col = ih->data->num_col;
  int max_lin, i;

  if (!data || !data->cell_bgs || num_col < 1)
    return 0;

  max_lin = data->is_virtual ? data->alloc_num_lin : ih->data->num_lin;
  for (i = 0; i < max_lin * num_col; i++)
  {
    Evas_Object* cell = data->cell_bgs[i];
    if (cell)
    {
      Eina_Rect geom = efl_gfx_entity_geometry_get(cell);
      if (x >= geom.x && x < geom.x + geom.w && y >= geom.y && y < geom.y + geom.h)
      {
        int pool_row = i / num_col + 1;
        *lin = data->is_virtual ? data->first_visible_row + pool_row - 1 : pool_row;
        *col = i % num_col + 1;
        return *lin >= 1 && *lin <= ih->data->num_lin;
      }
    }
  }
  return 0;
}

static void eflTableCellsPointerMove(void* data, const Efl_Event* ev)
{
  Ihandle* ih = (Ihandle*)data;
  Efl_Input_Pointer* pointer = ev->info;
  Eina_Position2D pos;
  int lin, col;

  if (!iupAttribGet(ih, "_IUPEFL_CELLS_PRESS"))
    return;

  pos = efl_input_pointer_position_get(pointer);
  if (eflTableCellAt(ih, pos.x, pos.y, &lin, &col))
    iupTableCellsExtendTo(ih, lin, col);
}

static void eflTableCellsPointerUp(void* data, const Efl_Event* ev)
{
  Ihandle* ih = (Ihandle*)data;
  (void)ev;
  iupAttribSet(ih, "_IUPEFL_CELLS_PRESS", NULL);
}

static void eflTableMoveRowData(Ihandle* ih, int from, int to)
{
  int col;
  int num_col = ih->data->num_col;

  for (col = 1; col <= num_col; col++)
  {
    char name[50];
    char* saved;
    int l;

    snprintf(name, sizeof(name), "CELLVALUE%d:%d", from, col);
    saved = iupAttribGet(ih, name);
    saved = saved ? iupStrDup(saved) : NULL;

    if (from < to)
      for (l = from; l < to; l++)
      {
        char cur[50], nxt[50];
        snprintf(cur, sizeof(cur), "CELLVALUE%d:%d", l, col);
        snprintf(nxt, sizeof(nxt), "CELLVALUE%d:%d", l + 1, col);
        iupAttribSetStr(ih, cur, iupAttribGet(ih, nxt));
      }
    else
      for (l = from; l > to; l--)
      {
        char cur[50], prv[50];
        snprintf(cur, sizeof(cur), "CELLVALUE%d:%d", l, col);
        snprintf(prv, sizeof(prv), "CELLVALUE%d:%d", l - 1, col);
        iupAttribSetStr(ih, cur, iupAttribGet(ih, prv));
      }

    snprintf(name, sizeof(name), "CELLVALUE%d:%d", to, col);
    iupAttribSetStr(ih, name, saved);
    if (saved)
      free(saved);

    if (ih->data->show_image)
    {
      char* img = iupAttribGetId2(ih, "_IUPEFL_CELLIMAGE", from, col);
      char* saved_img = img ? iupStrDup(img) : NULL;

      if (from < to)
        for (l = from; l < to; l++)
          iupAttribSetStrId2(ih, "_IUPEFL_CELLIMAGE", l, col, iupAttribGetId2(ih, "_IUPEFL_CELLIMAGE", l + 1, col));
      else
        for (l = from; l > to; l--)
          iupAttribSetStrId2(ih, "_IUPEFL_CELLIMAGE", l, col, iupAttribGetId2(ih, "_IUPEFL_CELLIMAGE", l - 1, col));

      iupAttribSetStrId2(ih, "_IUPEFL_CELLIMAGE", to, col, saved_img);
      if (saved_img)
        free(saved_img);
    }
  }
}

static void eflTableMoveRow(Ihandle* ih, int from, int to, int attribs)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  int num_lin = ih->data->num_lin;

  if (from == to || from < 1 || to < 1 || from > num_lin || to > num_lin)
    return;

  eflTableMoveRowData(ih, from, to);
  if (attribs)
    iupTableMoveLinAttribs(ih, from, to);

  if (data)
  {
    if (data->selected_lin == from)
      data->selected_lin = to;
    else if (from < to && data->selected_lin > from && data->selected_lin <= to)
      data->selected_lin--;
    else if (from > to && data->selected_lin >= to && data->selected_lin < from)
      data->selected_lin++;

    eflTableRefreshCells(ih);
    eflTableUpdateFocusCell(ih);
  }
}

static Evas_Object* efl_table_row_drag_indicator = NULL;

static void eflTableHideRowDragIndicator(Ihandle* ih)
{
  (void)ih;
  if (efl_table_row_drag_indicator)
    efl_gfx_entity_visible_set(efl_table_row_drag_indicator, EINA_FALSE);
}

static void eflTableUpdateRowDragIndicator(Ihandle* ih, int target)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  int num_lin = ih->data->num_lin;
  int num_col = ih->data->num_col;
  int source = iupAttribGetInt(ih, "_IUPTABLE_ROWDRAG_SOURCE");
  int x, y, w;

  if (!data || !data->cell_bgs || num_col < 1 || num_lin < 1)
    return;

  if (target == source - 1 || target == source)
  {
    eflTableHideRowDragIndicator(ih);
    return;
  }

  {
    Eina_Rect gl = efl_gfx_entity_geometry_get(data->cell_bgs[0]);
    Eina_Rect gr = efl_gfx_entity_geometry_get(data->cell_bgs[num_col - 1]);
    x = gl.x;
    w = (gr.x + gr.w) - gl.x;
  }

  if (target < num_lin)
  {
    Eina_Rect g = efl_gfx_entity_geometry_get(data->cell_bgs[target * num_col]);
    y = g.y;
  }
  else
  {
    Eina_Rect g = efl_gfx_entity_geometry_get(data->cell_bgs[(num_lin - 1) * num_col]);
    y = g.y + g.h;
  }

  if (!efl_table_row_drag_indicator)
  {
    efl_table_row_drag_indicator = efl_add(EFL_CANVAS_RECTANGLE_CLASS, evas_object_evas_get(data->table));
    efl_gfx_color_set(efl_table_row_drag_indicator, 0, 120, 215, 255);
  }

  efl_gfx_entity_position_set(efl_table_row_drag_indicator, EINA_POSITION2D(x, y - 1));
  efl_gfx_entity_size_set(efl_table_row_drag_indicator, EINA_SIZE2D(w, 2));
  efl_gfx_entity_visible_set(efl_table_row_drag_indicator, EINA_TRUE);
  efl_gfx_stack_raise_to_top(efl_table_row_drag_indicator);
}

static void eflTableRowDragPointerMove(void* cb_data, const Efl_Event* ev)
{
  Ihandle* ih = (Ihandle*)cb_data;
  Efl_Input_Pointer* pointer = ev->info;
  Eina_Position2D pos;
  int target, old_target;

  if (!iupAttribGet(ih, "_IUPTABLE_ROWDRAG_SOURCE"))
    return;

  pos = efl_input_pointer_position_get(pointer);

  if (!iupAttribGetInt(ih, "_IUPTABLE_ROWDRAGGING"))
  {
    int start_x = iupAttribGetInt(ih, "_IUPTABLE_ROWDRAG_START_X");
    int start_y = iupAttribGetInt(ih, "_IUPTABLE_ROWDRAG_START_Y");
    if (abs(pos.x - start_x) > 5 || abs(pos.y - start_y) > 5)
      iupAttribSetInt(ih, "_IUPTABLE_ROWDRAGGING", 1);
    else
      return;
  }

  target = eflTableFindTargetRow(ih, pos.y);
  if (target < 0)
    return;

  old_target = iupAttribGetInt(ih, "_IUPTABLE_ROWDRAG_TARGET") - 1;
  if (target != old_target)
  {
    iupAttribSetInt(ih, "_IUPTABLE_ROWDRAG_TARGET", target + 1);
    eflTableUpdateRowDragIndicator(ih, target);
  }
}

static void eflTableRowDragPointerUp(void* cb_data, const Efl_Event* ev)
{
  Ihandle* ih = (Ihandle*)cb_data;
  int is_dragging, source, target;

  (void)ev;

  if (!iupAttribGet(ih, "_IUPTABLE_ROWDRAG_SOURCE"))
    return;

  is_dragging = iupAttribGetInt(ih, "_IUPTABLE_ROWDRAGGING");
  source = iupAttribGetInt(ih, "_IUPTABLE_ROWDRAG_SOURCE");
  target = iupAttribGetInt(ih, "_IUPTABLE_ROWDRAG_TARGET") - 1;

  iupAttribSet(ih, "_IUPTABLE_ROWDRAGGING", NULL);
  iupAttribSet(ih, "_IUPTABLE_ROWDRAG_SOURCE", NULL);
  iupAttribSet(ih, "_IUPTABLE_ROWDRAG_TARGET", NULL);
  iupAttribSet(ih, "_IUPTABLE_ROWDRAG_START_X", NULL);
  iupAttribSet(ih, "_IUPTABLE_ROWDRAG_START_Y", NULL);

  eflTableHideRowDragIndicator(ih);

  if (is_dragging && target >= 0)
  {
    int is_ctrl = 0;
    int src0 = source - 1;
    if (iupTableCallDragDropCb(ih, src0, target, &is_ctrl) == IUP_CONTINUE)
    {
      int num_lin = ih->data->num_lin;
      int to = (target > src0) ? target - 1 : target;
      if (to >= num_lin) to = num_lin - 1;
      if (to < 0) to = 0;
      eflTableMoveRow(ih, source, to + 1, 1);
    }
  }
}

static void eflTableResizeCallback(void* data, const Efl_Event* ev)
{
  Ihandle* ih = (Ihandle*)data;
  IeflTableData* table_data = IEFL_TABLE_DATA(ih);

  (void)ev;

  if (!iupObjectCheck(ih))
    return;

  if (table_data && table_data->scroller && table_data->table)
  {
    Evas_Coord vp_w, table_w, table_h;
    {
      Eina_Rect sg = efl_gfx_entity_geometry_get(table_data->scroller);
      Eina_Rect tg = efl_gfx_entity_geometry_get(table_data->table);
      vp_w = sg.w;
      table_w = tg.w; table_h = tg.h;
    }

    if (vp_w > table_w && vp_w > 0)
      efl_gfx_entity_size_set(table_data->table, EINA_SIZE2D(vp_w, table_h));
  }

  eflTableUpdateFocusCell(ih);
}

static void eflTableFocusRectJob(void* data)
{
  Ihandle* ih = (Ihandle*)data;

  iupAttribSet(ih, "_IUP_EFL_FOCUSRECT_JOB", NULL);

  if (!iupObjectCheck(ih))
    return;

  eflTableUpdateFocusCell(ih);
}

static void eflTableFocusInCallback(void* data, Evas_Object* obj, void* event_info)
{
  Ihandle* ih = (Ihandle*)data;
  IeflTableData* table_data = IEFL_TABLE_DATA(ih);

  (void)event_info;

  if (!iupObjectCheck(ih) || !table_data)
    return;

  table_data->has_focus = 1;
  eflTableUpdateFocusCell(ih);

  evas_object_focus_set(obj, EINA_TRUE);

  if (iupdrvIsActive(ih))
    iupCallGetFocusCb(ih);
}

static void eflTableFocusOutCallback(void* data, Evas_Object* obj, void* event_info)
{
  Ihandle* ih = (Ihandle*)data;
  IeflTableData* table_data = IEFL_TABLE_DATA(ih);

  (void)obj;
  (void)event_info;

  if (!iupObjectCheck(ih) || !table_data)
    return;

  if (table_data->editing_lin > 0)
    return;

  table_data->has_focus = 0;
  eflTableUpdateFocusCell(ih);

  iupCallKillFocusCb(ih);
}

/****************************************************************************
 * Editing Support
 ****************************************************************************/

static int eflTableIsCellEditable(Ihandle* ih, int col)
{
  char name[50];
  char* editable_str;

  snprintf(name, sizeof(name), "EDITABLE%d", col);
  editable_str = iupAttribGet(ih, name);
  if (!editable_str)
    editable_str = iupAttribGet(ih, "EDITABLE");

  return iupStrBoolean(editable_str);
}

static void eflTableEndCellEdit(Ihandle* ih, int apply);

static Eo* eflTableEditKeyTarget(Eo* entry)
{
  Eo* text_obj = efl_text_cursor_object_text_object_get(efl_text_interactive_main_cursor_get(entry));
  return text_obj ? text_obj : entry;
}

static void eflTableEditKeyDownCallback(void* data, const Efl_Event* ev)
{
  Ihandle* ih = (Ihandle*)data;
  const char* keyname;

  if (!iupObjectCheck(ih))
    return;

  keyname = efl_input_key_name_get(ev->info);
  if (!keyname)
    return;

  if (!strcmp(keyname, "Return") || !strcmp(keyname, "KP_Enter") || !strcmp(keyname, "Tab") || !strcmp(keyname, "ISO_Left_Tab"))
  {
    efl_input_processed_set(ev->info, EINA_TRUE);
    eflTableEndCellEdit(ih, 1);
  }
  else if (!strcmp(keyname, "Escape"))
  {
    efl_input_processed_set(ev->info, EINA_TRUE);
    eflTableEndCellEdit(ih, 0);
  }
}

static void eflTableEditReport(Ihandle* ih, Eo* entry)
{
  IeflTableData* table_data = IEFL_TABLE_DATA(ih);
  IFniis edition_cb = (IFniis)IupGetCallback(ih, "EDITCHANGED_CB");
  const char* text;

  if (!edition_cb || !table_data || table_data->editing_lin == 0)
    return;

  text = efl_text_get(entry);
  if (!text)
    text = "";

  if (edition_cb(ih, table_data->editing_lin, table_data->editing_col, (char*)text) == IUP_IGNORE)
  {
    const char* last = iupAttribGet(ih, "_IUPEFL_EDIT_TEXT");
    Efl_Text_Cursor_Object* cursor = efl_text_interactive_main_cursor_get(entry);
    int pos = cursor ? efl_text_cursor_object_position_get(cursor) : 0;
    int added = (int)eina_unicode_utf8_get_len(text) - (last ? (int)eina_unicode_utf8_get_len(last) : 0);
    if (added > 0)
      pos -= added;
    iupAttribSet(ih, "_IUPEFL_EDIT_REVERT", "1");
    efl_text_set(entry, last ? last : "");
    iupeflTextSetCursor(entry, pos > 0 ? pos : 0);
    iupAttribSet(ih, "_IUPEFL_EDIT_REVERT", NULL);
    return;
  }

  iupAttribSetStr(ih, "_IUPEFL_EDIT_TEXT", text);
}

static void eflTableEditDeleteJob(void* data)
{
  Ihandle* ih = (Ihandle*)data;
  Eo* entry;

  if (!iupObjectCheck(ih))
    return;

  entry = (Eo*)iupAttribGet(ih, "_IUPEFL_EDIT_PENDING");
  iupAttribSet(ih, "_IUPEFL_EDIT_JOB", NULL);
  iupAttribSet(ih, "_IUPEFL_EDIT_PENDING", NULL);
  if (entry)
    eflTableEditReport(ih, entry);
}

static void eflTableEditChangedCallback(void* data, const Efl_Event* ev)
{
  Ihandle* ih = (Ihandle*)data;
  IeflTableData* table_data = IEFL_TABLE_DATA(ih);
  Efl_Text_Change_Info* info = (Efl_Text_Change_Info*)ev->info;
  Ecore_Job* job;

  if (!iupObjectCheck(ih) || !table_data || table_data->editing_lin == 0 || iupAttribGet(ih, "_IUPEFL_EDIT_REVERT"))
    return;

  job = (Ecore_Job*)iupAttribGet(ih, "_IUPEFL_EDIT_JOB");

  if (info && info->type == EFL_TEXT_CHANGE_TYPE_REMOVE)
  {
    if (!job)
      iupAttribSet(ih, "_IUPEFL_EDIT_JOB", (char*)ecore_job_add(eflTableEditDeleteJob, ih));
    iupAttribSet(ih, "_IUPEFL_EDIT_PENDING", (char*)ev->object);
    return;
  }

  if (job)
  {
    ecore_job_del(job);
    iupAttribSet(ih, "_IUPEFL_EDIT_JOB", NULL);
    iupAttribSet(ih, "_IUPEFL_EDIT_PENDING", NULL);
  }

  eflTableEditReport(ih, ev->object);
}

static void eflTableStartCellEdit(Ihandle* ih, int lin, int col)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  int num_col = ih->data->num_col;
  int idx;
  Evas_Object* entry;
  IFnii editbegin_cb;
  char* current_value;

  if (!data || data->is_virtual)
    return;

  if (lin < 1 || lin > ih->data->num_lin || col < 1 || col > num_col)
    return;

  if (!eflTableIsCellEditable(ih, col))
    return;

  if (data->editing_lin > 0)
    eflTableEndCellEdit(ih, 1);

  editbegin_cb = (IFnii)IupGetCallback(ih, "EDITBEGIN_CB");
  if (editbegin_cb)
  {
    int ret = editbegin_cb(ih, lin, col);
    if (ret == IUP_IGNORE)
      return;
  }

  idx = (lin - 1) * num_col + (col - 1);
  entry = data->cell_labels ? data->cell_labels[idx] : NULL;
  if (!entry)
    return;

  current_value = eflTableGetCellText(ih, lin, col);
  if (data->original_value)
    free(data->original_value);
  data->original_value = current_value ? strdup(current_value) : NULL;

  data->editing_lin = lin;
  data->editing_col = col;

  efl_text_set(entry, current_value ? current_value : "");
  iupAttribSetStr(ih, "_IUPEFL_EDIT_TEXT", current_value ? current_value : "");

  efl_text_interactive_selection_allowed_set(entry, EINA_TRUE);
  efl_text_interactive_editable_set(entry, EINA_TRUE);
  elm_object_tree_focus_allow_set(data->table, EINA_TRUE);
  elm_object_focus_set(entry, EINA_TRUE);
  efl_text_interactive_all_select(entry);

  efl_event_callback_priority_add(eflTableEditKeyTarget(entry), EFL_EVENT_KEY_DOWN, EFL_CALLBACK_PRIORITY_BEFORE, eflTableEditKeyDownCallback, ih);
  efl_event_callback_add(entry, EFL_TEXT_INTERACTIVE_EVENT_CHANGED_USER, eflTableEditChangedCallback, ih);
}

static void eflTableEndCellEdit(Ihandle* ih, int apply)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  int num_col = ih->data->num_col;
  int idx;
  Evas_Object* entry;
  char* new_text = NULL;
  int lin, col;
  IFniisi editend_cb;
  IFnii valuechanged_cb;

  if (!data || data->editing_lin == 0)
    return;

  if (iupAttribGet(ih, "_IUPEFL_EDIT_JOB"))
  {
    ecore_job_del((Ecore_Job*)iupAttribGet(ih, "_IUPEFL_EDIT_JOB"));
    eflTableEditDeleteJob(ih);
  }

  lin = data->editing_lin;
  col = data->editing_col;

  idx = (lin - 1) * num_col + (col - 1);
  entry = data->cell_labels ? data->cell_labels[idx] : NULL;
  if (!entry)
  {
    data->editing_lin = 0;
    data->editing_col = 0;
    if (data->original_value)
    {
      free(data->original_value);
      data->original_value = NULL;
    }
    return;
  }

  {
    const char* t = efl_text_get(entry);
    new_text = t ? strdup(t) : NULL;
  }

  editend_cb = (IFniisi)IupGetCallback(ih, "EDITEND_CB");
  if (editend_cb)
  {
    if (editend_cb(ih, lin, col, new_text, apply) == IUP_IGNORE)
      apply = 0;
  }

  efl_event_callback_del(eflTableEditKeyTarget(entry), EFL_EVENT_KEY_DOWN, eflTableEditKeyDownCallback, ih);
  efl_event_callback_del(entry, EFL_TEXT_INTERACTIVE_EVENT_CHANGED_USER, eflTableEditChangedCallback, ih);

  if (apply)
  {
    if (!data->original_value || strcmp(new_text ? new_text : "", data->original_value ? data->original_value : "") != 0)
    {
      iupdrvTableSetCellValue(ih, lin, col, new_text);

      valuechanged_cb = (IFnii)IupGetCallback(ih, "VALUECHANGED_CB");
      if (valuechanged_cb)
        valuechanged_cb(ih, lin, col);
    }
    else
    {
      eflTableUpdateCellLabel(ih, lin, col);
    }
  }
  else
  {
    eflTableUpdateCellLabel(ih, lin, col);
  }

  efl_text_interactive_editable_set(entry, EINA_FALSE);
  efl_text_interactive_selection_allowed_set(entry, EINA_FALSE);
  elm_object_tree_focus_allow_set(data->table, EINA_FALSE);

  data->editing_lin = 0;
  data->editing_col = 0;

  if (new_text)
    free(new_text);

  if (data->original_value)
  {
    free(data->original_value);
    data->original_value = NULL;
  }

  if (data->scroller)
  {
    elm_object_focus_set(data->scroller, EINA_TRUE);
    evas_object_focus_set(data->scroller, EINA_TRUE);
  }
}

static void eflTableHeaderClickCallback(void* cb_data, const Efl_Event* ev)
{
  Ihandle* ih = (Ihandle*)cb_data;
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  Efl_Input_Pointer* pointer = ev->info;
  int col = 0;
  int i;

  if (!data || !data->header_labels)
    return;

  for (i = 0; i < ih->data->num_col; i++)
  {
    if (data->header_labels[i] == ev->object)
    {
      col = i + 1;
      break;
    }
  }
  if (col == 0)
    return;

  if (ih->data->user_resize && efl_input_pointer_button_get(pointer) == 1)
  {
    Eina_Position2D pointer_pos = efl_input_pointer_position_get(pointer);
    int resize_col = eflTableIsNearColumnBorder(ih, pointer_pos.x);
    if (resize_col > 0)
    {
      iupAttribSetInt(ih, "_IUPTABLE_RESIZE_COL", resize_col);
      iupAttribSetInt(ih, "_IUPTABLE_RESIZE_START_X", pointer_pos.x);
      iupAttribSetInt(ih, "_IUPTABLE_RESIZE_START_WIDTH", data->col_widths[resize_col - 1]);
      return;
    }
  }

  if (iupAttribGetBoolean(ih, "ALLOWREORDER") && efl_input_pointer_button_get(pointer) == 1)
  {
    Eina_Position2D pointer_pos = efl_input_pointer_position_get(pointer);
    iupAttribSetInt(ih, "_IUPTABLE_DRAG_SOURCE", col);
    iupAttribSetInt(ih, "_IUPTABLE_DRAG_TARGET", col);
    iupAttribSetInt(ih, "_IUPTABLE_DRAG_START_X", pointer_pos.x);
    iupAttribSetInt(ih, "_IUPTABLE_DRAG_START_Y", pointer_pos.y);
    return;
  }

  eflTableDoSort(ih, col);
}

static void eflTableCellClickCallback(void* data, const Efl_Event* ev)
{
  Ihandle* ih = (Ihandle*)data;
  IeflTableData* table_data = IEFL_TABLE_DATA(ih);
  Efl_Input_Pointer* pointer = ev->info;
  IFniis cb;
  int lin = 0, col = 0;
  int num_col = ih->data->num_col;
  int max_lin;
  int i;
  int is_double_click = 0;

  if (!iupdrvIsActive(ih))
    return;

  if (!table_data || !table_data->cell_labels)
    return;

  if (efl_input_pointer_double_click_get(pointer))
    is_double_click = 1;

  max_lin = table_data->is_virtual ? table_data->alloc_num_lin : ih->data->num_lin;

  for (i = 0; i < max_lin * num_col; i++)
  {
    if (table_data->cell_labels[i] == ev->object)
    {
      int pool_row = (i / num_col) + 1;
      col = (i % num_col) + 1;
      if (table_data->is_virtual)
        lin = table_data->first_visible_row + pool_row - 1;
      else
        lin = pool_row;
      break;
    }
  }

  if (lin == 0)
    return;

  cb = (IFniis)IupGetCallback(ih, "CLICK_CB");
  if (cb)
  {
    char status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;
    Evas* evas = evas_object_evas_get(iupeflGetWidget(ih));
    int ret;

    iupeflButtonKeySetStatus(evas ? (Evas_Modifier*)evas_key_modifier_get(evas) : NULL,
                             efl_input_pointer_button_get(pointer), status, is_double_click);
    ret = cb(ih, lin, col, status);
    if (!iupObjectCheck(ih))
      return;
    if (ret == IUP_CLOSE)
      IupExitLoop();
    else if (ret == IUP_IGNORE)
      return;
  }

  if (ih->data->show_dragdrop && !table_data->is_virtual)
  {
    Eina_Position2D pos = efl_input_pointer_position_get(pointer);
    iupAttribSetInt(ih, "_IUPTABLE_ROWDRAG_SOURCE", lin);
    iupAttribSetInt(ih, "_IUPTABLE_ROWDRAG_TARGET", 0);
    iupAttribSetInt(ih, "_IUPTABLE_ROWDRAG_START_X", pos.x);
    iupAttribSetInt(ih, "_IUPTABLE_ROWDRAG_START_Y", pos.y);
  }

  if (iupTableCellsMode(ih) && efl_input_pointer_button_get(pointer) == 1)
  {
    Evas* evas = evas_object_evas_get(iupeflGetWidget(ih));
    const Evas_Modifier* mods = evas ? evas_key_modifier_get(evas) : NULL;
    if (mods && evas_key_modifier_is_set(mods, "Shift"))
    {
      iupTableCellsExtendTo(ih, lin, col);
      return;
    }
  }

  int prev_lin = table_data->selected_lin;
  int prev_col = table_data->selected_col;

  int keep = efl_input_pointer_button_get(pointer) == 3 && iupTableRightClickKeepsSelection(ih, lin);

  table_data->selected_lin = lin;
  table_data->selected_col = col;
  if (efl_input_pointer_button_get(pointer) == 3)
    iupAttribSet(ih, "_IUPTABLE_CELLS_KEEP", "1");
  iupTableCellsCollapse(ih);
  iupAttribSet(ih, "_IUPTABLE_CELLS_KEEP", NULL);
  if (iupTableCellsMode(ih) && efl_input_pointer_button_get(pointer) == 1)
    iupAttribSet(ih, "_IUPEFL_CELLS_PRESS", "1");

  char* selmode = iupAttribGetStr(ih, "SELECTIONMODE");

  if (!iupStrEqualNoCase(selmode, "NONE") && !iupTableCellsMode(ih))
  {
    Evas* evas = evas_object_evas_get(iupeflGetWidget(ih));
    const Evas_Modifier* mods = evas ? evas_key_modifier_get(evas) : NULL;
    int is_shift = mods && evas_key_modifier_is_set(mods, "Shift");
    int is_ctrl = mods && evas_key_modifier_is_set(mods, "Control");

    if (iupStrEqualNoCase(selmode, "MULTIPLE") && is_shift && table_data->anchor_row > 0)
      eflTableSelectRange(ih, table_data->anchor_row, lin);
    else if (iupStrEqualNoCase(selmode, "MULTIPLE") && is_ctrl)
    {
      eflTableSelectRow(ih, lin, !eflTableRowSelected(ih, lin), 0);
      table_data->anchor_row = lin;
    }
    else if (!keep)
    {
      eflTableSelectRow(ih, lin, 1, 1);
      table_data->anchor_row = lin;
    }
  }

  if (table_data->cell_bgs)
  {
    int row, c;
    for (row = 0; row < max_lin; row++)
    {
      for (c = 0; c < num_col; c++)
      {
        int idx = row * num_col + c;
        Evas_Object* cell_bg = table_data->cell_bgs[idx];
        if (cell_bg)
        {
          int actual_row = table_data->is_virtual ? (table_data->first_visible_row - 1 + row) : row;
          if (eflTableRowSelected(ih, actual_row + 1))
          {
            efl_gfx_color_set(cell_bg, table_data->sel_r, table_data->sel_g, table_data->sel_b, 200);
          }
          else
          {
            unsigned char r, g, b;
            eflTableGetCellBgColor(ih, actual_row + 1, c + 1, &r, &g, &b);
            efl_gfx_color_set(cell_bg, r, g, b, 255);
          }
        }
      }
    }
  }

  eflTableUpdateFocusCell(ih);

  if (table_data->scroller)
  {
    elm_object_focus_set(table_data->scroller, EINA_TRUE);
    evas_object_focus_set(table_data->scroller, EINA_TRUE);
  }

  if (lin != prev_lin || col != prev_col)
  {
    IFnii enteritem_cb = (IFnii)IupGetCallback(ih, "ENTERITEM_CB");
    if (enteritem_cb)
      enteritem_cb(ih, lin, col);
  }

  if (!keep)
    iupTableCallMultiSelectionCb(ih);

  if (is_double_click && eflTableIsCellEditable(ih, col))
  {
    eflTableStartCellEdit(ih, lin, col);
  }
  else if (efl_input_pointer_button_get(pointer) == 3)
  {
    IFnii rcb = (IFnii)IupGetCallback(ih, "RIGHTCLICK_CB");
    if (rcb)
      rcb(ih, lin, col);
  }
}

static Evas_Object* eflTableCreateCellWidget(Ihandle* ih, Evas_Object* parent, const char* text, int is_header, int lin, int col)
{
  Evas_Object* entry = efl_add(EFL_UI_TEXTBOX_CLASS, parent);

  efl_ui_textbox_scrollable_set(entry, EINA_FALSE);
  efl_text_multiline_set(entry, EINA_FALSE);
  efl_text_interactive_editable_set(entry, EINA_FALSE);
  efl_text_interactive_selection_allowed_set(entry, EINA_FALSE);
  efl_ui_textbox_cnp_dnd_mode_set(entry, EFL_UI_TEXTBOX_CNP_CONTENT_NOTHING);

  eflTableApplyCellText(ih, entry, lin, col, text, is_header);

  efl_gfx_hint_align_set(entry, EVAS_HINT_FILL, EVAS_HINT_FILL);
  efl_gfx_hint_weight_set(entry, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
  efl_gfx_entity_visible_set(entry, EINA_TRUE);

  return entry;
}

static void eflTableDeleteCells(Ihandle* ih)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  int alloc_col, alloc_lin;
  int i;

  if (!data)
    return;

  data->editing_lin = 0;
  data->editing_col = 0;
  if (data->original_value)
  {
    free(data->original_value);
    data->original_value = NULL;
  }

  /* Use allocated sizes, not current ih->data values which may have changed */
  alloc_col = data->alloc_num_col;
  alloc_lin = data->alloc_num_lin;

  if (data->header_labels)
  {
    for (i = 0; i < alloc_col; i++)
    {
      if (data->header_labels[i])
      {
        efl_del(data->header_labels[i]);
        data->header_labels[i] = NULL;
      }
    }
    free(data->header_labels);
    data->header_labels = NULL;
  }

  if (data->header_bgs)
  {
    for (i = 0; i < alloc_col; i++)
    {
      if (data->header_bgs[i])
      {
        efl_del(data->header_bgs[i]);
        data->header_bgs[i] = NULL;
      }
    }
    free(data->header_bgs);
    data->header_bgs = NULL;
  }

  if (data->cell_containers)
  {
    for (i = 0; i < alloc_lin * alloc_col; i++)
    {
      if (data->cell_containers[i])
      {
        efl_del(data->cell_containers[i]);
        data->cell_containers[i] = NULL;
      }
    }
    free(data->cell_containers);
    data->cell_containers = NULL;

    /* Entries and images were children of containers, already deleted */
    free(data->cell_labels);
    data->cell_labels = NULL;
    free(data->cell_images);
    data->cell_images = NULL;
  }
  else if (data->cell_labels)
  {
    for (i = 0; i < alloc_lin * alloc_col; i++)
    {
      if (data->cell_labels[i])
      {
        efl_del(data->cell_labels[i]);
        data->cell_labels[i] = NULL;
      }
    }
    free(data->cell_labels);
    data->cell_labels = NULL;
  }

  if (data->cell_bgs)
  {
    for (i = 0; i < alloc_lin * alloc_col; i++)
    {
      if (data->cell_bgs[i])
      {
        efl_del(data->cell_bgs[i]);
        data->cell_bgs[i] = NULL;
      }
    }
    free(data->cell_bgs);
    data->cell_bgs = NULL;
  }

  if (data->header_table)
    elm_table_clear(data->header_table, EINA_TRUE);
  if (data->table)
    elm_table_clear(data->table, EINA_TRUE);
  data->top_spacer = NULL;
  data->bottom_spacer = NULL;

  data->alloc_num_col = 0;
  data->alloc_num_lin = 0;
}

static void eflTableClearCells(Ihandle* ih)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  Evas* evas = (data && data->table) ? evas_object_evas_get(data->table) : NULL;

  if (evas)
    evas_event_freeze(evas);
  eflTableDeleteCells(ih);
  if (evas)
    evas_event_thaw(evas);
}

static void eflTableBuildCells(Ihandle* ih)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  int num_col = ih->data->num_col;
  int num_lin = ih->data->num_lin;
  int col, lin;
  Evas_Object* label;
  Evas_Object* bg;
  char* text;
  int col_width;

  if (!data || !data->table)
    return;

  eflTableClearCells(ih);

  if (num_col <= 0)
    return;

  if (!data->col_widths)
  {
    data->col_widths = (int*)calloc(num_col, sizeof(int));
    for (col = 0; col < num_col; col++)
    {
      if (eflTableColHasExplicitWidth(ih, col + 1))
      {
        char name[50];
        char* width_str;
        int width = DEFAULT_COL_WIDTH;

        snprintf(name, sizeof(name), "RASTERWIDTH%d", col + 1);
        width_str = iupAttribGet(ih, name);
        if (!width_str)
        {
          snprintf(name, sizeof(name), "WIDTH%d", col + 1);
          width_str = iupAttribGet(ih, name);
        }

        if (width_str && iupStrToInt(width_str, &width) && width > 0)
          data->col_widths[col] = width;
        else
          data->col_widths[col] = DEFAULT_COL_WIDTH;
      }
      else
        data->col_widths[col] = eflTableCalculateColumnWidth(ih, col + 1);
    }
  }

  data->header_labels = (Evas_Object**)calloc(num_col, sizeof(Evas_Object*));
  data->header_bgs = (Evas_Object**)calloc(num_col, sizeof(Evas_Object*));
  data->alloc_num_col = num_col;

  for (col = 0; col < num_col; col++)
  {
    char name[50];
    unsigned char bg_r, bg_g, bg_b;
    int is_last_col = (col == num_col - 1);
    int should_stretch = is_last_col && ih->data->stretch_last && !eflTableColHasExplicitWidth(ih, col + 1);

    snprintf(name, sizeof(name), "COLTITLE%d", col + 1);
    text = iupAttribGet(ih, name);
    if (!text)
    {
      snprintf(name, sizeof(name), "Col %d", col + 1);
      text = name;
    }

    col_width = data->col_widths[col];

    bg = efl_add(EFL_CANVAS_RECTANGLE_CLASS, evas_object_evas_get(data->table));
    eflTableGetCellBgColor(ih, 0, col + 1, &bg_r, &bg_g, &bg_b);
    efl_gfx_color_set(bg, bg_r, bg_g, bg_b, 255);
    efl_gfx_hint_size_min_set(bg, EINA_SIZE2D(col_width, data->header_height));
    efl_gfx_hint_weight_set(bg, should_stretch ? EVAS_HINT_EXPAND : 0.0, 0.0);
    efl_gfx_hint_align_set(bg, EVAS_HINT_FILL, EVAS_HINT_FILL);
    efl_gfx_entity_visible_set(bg, EINA_TRUE);
    elm_table_pack(data->header_table, bg, col, 0, 1, 1);
    data->header_bgs[col] = bg;

    label = eflTableCreateCellWidget(ih, data->header_table, text, 1, 0, col + 1);
    efl_gfx_hint_size_min_set(label, EINA_SIZE2D(col_width, data->header_height));
    efl_gfx_hint_weight_set(label, should_stretch ? EVAS_HINT_EXPAND : 0.0, 0.0);
    elm_table_pack(data->header_table, label, col, 0, 1, 1);
    data->header_labels[col] = label;
    efl_event_callback_add(label, EFL_EVENT_POINTER_DOWN, eflTableHeaderClickCallback, ih);
    efl_event_callback_add(label, EFL_EVENT_POINTER_MOVE, eflTableDragPointerMove, ih);
    efl_event_callback_add(label, EFL_EVENT_POINTER_UP, eflTableDragPointerUp, ih);
  }

  if (num_lin <= 0)
    return;

  data->cell_labels = (Evas_Object**)calloc(num_lin * num_col, sizeof(Evas_Object*));
  data->cell_bgs = (Evas_Object**)calloc(num_lin * num_col, sizeof(Evas_Object*));
  if (ih->data->show_image)
  {
    data->cell_images = (Evas_Object**)calloc(num_lin * num_col, sizeof(Evas_Object*));
    data->cell_containers = (Evas_Object**)calloc(num_lin * num_col, sizeof(Evas_Object*));
  }
  data->alloc_num_lin = num_lin;

  {
    int should_stretch_last = ih->data->stretch_last && !eflTableColHasExplicitWidth(ih, num_col);

    for (lin = 1; lin <= num_lin; lin++)
    {
      for (col = 1; col <= num_col; col++)
      {
        int idx = (lin - 1) * num_col + (col - 1);
        unsigned char bg_r, bg_g, bg_b;
        int is_last_col = (col == num_col);
        double weight_x = (is_last_col && should_stretch_last) ? EVAS_HINT_EXPAND : 0.0;

        col_width = data->col_widths[col - 1];

        bg = efl_add(EFL_CANVAS_RECTANGLE_CLASS, evas_object_evas_get(data->table));
        eflTableGetCellBgColor(ih, lin, col, &bg_r, &bg_g, &bg_b);
        efl_gfx_color_set(bg, bg_r, bg_g, bg_b, 255);

        efl_gfx_hint_size_min_set(bg, EINA_SIZE2D(col_width, data->row_height));
        efl_gfx_hint_weight_set(bg, weight_x, 0.0);
        efl_gfx_hint_align_set(bg, EVAS_HINT_FILL, EVAS_HINT_FILL);
        efl_gfx_entity_visible_set(bg, EINA_TRUE);

        /* Pack background first (lower z-order) */
        elm_table_pack(data->table, bg, col - 1, lin, 1, 1);
        data->cell_bgs[idx] = bg;

        text = eflTableGetCellText(ih, lin, col);
        label = eflTableCreateCellWidget(ih, data->table, text, 0, lin, col);

        if (ih->data->show_image)
        {
          Evas_Object* box;
          Evas_Object* image;
          char* image_name;

          box = elm_box_add(data->table);
          elm_box_horizontal_set(box, EINA_TRUE);
          elm_box_padding_set(box, 4, 0);
          efl_gfx_hint_align_set(box, EVAS_HINT_FILL, EVAS_HINT_FILL);
          efl_gfx_hint_weight_set(box, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);

          image = efl_add(EFL_CANVAS_IMAGE_CLASS, box);
          efl_gfx_hint_align_set(image, 0.0, 0.5);
          efl_gfx_hint_weight_set(image, 0.0, 0.0);
          efl_gfx_entity_visible_set(image, EINA_FALSE);
          elm_box_pack_end(box, image);

          efl_gfx_hint_align_set(label, EVAS_HINT_FILL, EVAS_HINT_FILL);
          efl_gfx_hint_weight_set(label, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
          elm_box_pack_end(box, label);

          efl_gfx_hint_size_min_set(box, EINA_SIZE2D(col_width, data->row_height));
          efl_gfx_hint_weight_set(box, weight_x, 0.0);
          efl_gfx_entity_visible_set(box, EINA_TRUE);

          efl_event_callback_add(label, EFL_EVENT_POINTER_DOWN, eflTableCellClickCallback, ih);
          efl_event_callback_add(label, EFL_EVENT_POINTER_MOVE, eflTableCellsPointerMove, ih);
          efl_event_callback_add(label, EFL_EVENT_POINTER_UP, eflTableCellsPointerUp, ih);
          if (ih->data->show_dragdrop)
          {
            efl_event_callback_add(label, EFL_EVENT_POINTER_MOVE, eflTableRowDragPointerMove, ih);
            efl_event_callback_add(label, EFL_EVENT_POINTER_UP, eflTableRowDragPointerUp, ih);
          }

          elm_table_pack(data->table, box, col - 1, lin, 1, 1);
          data->cell_containers[idx] = box;
          data->cell_labels[idx] = label;
          data->cell_images[idx] = image;

          image_name = eflTableGetCellImageName(ih, lin, col);
          eflTableUpdateCellImage(ih, image, image_name);
        }
        else
        {
          efl_gfx_hint_size_min_set(label, EINA_SIZE2D(col_width, data->row_height));
          efl_gfx_hint_weight_set(label, weight_x, 0.0);

          efl_event_callback_add(label, EFL_EVENT_POINTER_DOWN, eflTableCellClickCallback, ih);
          efl_event_callback_add(label, EFL_EVENT_POINTER_MOVE, eflTableCellsPointerMove, ih);
          efl_event_callback_add(label, EFL_EVENT_POINTER_UP, eflTableCellsPointerUp, ih);
          if (ih->data->show_dragdrop)
          {
            efl_event_callback_add(label, EFL_EVENT_POINTER_MOVE, eflTableRowDragPointerMove, ih);
            efl_event_callback_add(label, EFL_EVENT_POINTER_UP, eflTableRowDragPointerUp, ih);
          }

          elm_table_pack(data->table, label, col - 1, lin, 1, 1);
          data->cell_labels[idx] = label;
        }
      }
    }
  }

  {
    int need_dummy = !ih->data->stretch_last || eflTableColHasExplicitWidth(ih, num_col);
    if (need_dummy)
    {
      Evas_Object* dummy;
      unsigned char bg_r, bg_g, bg_b;

      dummy = efl_add(EFL_CANVAS_RECTANGLE_CLASS, evas_object_evas_get(data->table));
      eflTableGetCellBgColor(ih, 0, num_col + 1, &bg_r, &bg_g, &bg_b);
      efl_gfx_color_set(dummy, bg_r, bg_g, bg_b, 255);
      efl_gfx_hint_size_min_set(dummy, EINA_SIZE2D(1, data->header_height));
      efl_gfx_hint_weight_set(dummy, EVAS_HINT_EXPAND, 0.0);
      efl_gfx_hint_align_set(dummy, EVAS_HINT_FILL, EVAS_HINT_FILL);
      efl_gfx_entity_visible_set(dummy, EINA_TRUE);
      elm_table_pack(data->header_table, dummy, num_col, 0, 1, 1);

      for (lin = 1; lin <= num_lin; lin++)
      {
        dummy = efl_add(EFL_CANVAS_RECTANGLE_CLASS, evas_object_evas_get(data->table));
        eflTableGetCellBgColor(ih, lin, num_col + 1, &bg_r, &bg_g, &bg_b);
        efl_gfx_color_set(dummy, bg_r, bg_g, bg_b, 255);
        efl_gfx_hint_size_min_set(dummy, EINA_SIZE2D(1, data->row_height));
        efl_gfx_hint_weight_set(dummy, EVAS_HINT_EXPAND, 0.0);
        efl_gfx_hint_align_set(dummy, EVAS_HINT_FILL, EVAS_HINT_FILL);
        efl_gfx_entity_visible_set(dummy, EINA_TRUE);
        elm_table_pack(data->table, dummy, num_col, lin, 1, 1);
      }
    }
  }
}

static void eflTableRebuildCells(Ihandle* ih)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  Evas* evas = (data && data->table) ? evas_object_evas_get(data->table) : NULL;

  if (evas)
    evas_event_freeze(evas);
  eflTableBuildCells(ih);
  if (evas)
    evas_event_thaw(evas);
}

/****************************************************************************
 * Virtual Mode
 ****************************************************************************/

static void eflTableScrollJobCallback(void* data)
{
  Ihandle* ih = (Ihandle*)data;
  IeflTableData* table_data;

  if (!ih || !iupObjectCheck(ih))
    return;

  table_data = IEFL_TABLE_DATA(ih);
  if (table_data)
    table_data->scroll_job = NULL;

  eflTableUpdateVisibleRows(ih, 0);
  eflTableUpdateFocusCell(ih);
}

static void eflTableSyncHeader(IeflTableData* data)
{
  int x, y, w, h;
  if (!data->header_scroller || !data->scroller)
    return;
  elm_scroller_region_get(data->scroller, &x, &y, &w, &h);
  elm_scroller_region_show(data->header_scroller, x, 0, w, data->header_height);
}

static void eflTableSyncColumns(Ihandle* ih)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  int num_col = ih->data->num_col;
  int col;

  if (!data || !data->header_bgs || !data->cell_bgs || data->alloc_num_lin < 1 || data->alloc_num_col != num_col)
    return;

  for (col = 1; col <= num_col; col++)
  {
    int hw, dw;
    if (col == num_col && ih->data->stretch_last && !eflTableColHasExplicitWidth(ih, col))
      continue;
    if (!data->header_bgs[col - 1] || !data->cell_bgs[col - 1])
      continue;
    hw = efl_gfx_entity_geometry_get(data->header_bgs[col - 1]).w;
    dw = efl_gfx_entity_geometry_get(data->cell_bgs[col - 1]).w;
    if (hw > 0 && dw > 0 && hw != dw)
      iupdrvTableSetColWidth(ih, col, hw > dw ? hw : dw);
  }

  eflTableSyncHeader(data);
}

static void eflTableSyncColumnsJob(void* cb_data)
{
  Ihandle* ih = (Ihandle*)cb_data;
  IeflTableData* data;

  if (!ih || !iupObjectCheck(ih))
    return;
  data = IEFL_TABLE_DATA(ih);
  if (!data)
    return;
  data->colsync_job = NULL;
  eflTableSyncColumns(ih);
}

static void eflTableColumnsChanged(void* cb_data, const Efl_Event* ev)
{
  Ihandle* ih = (Ihandle*)cb_data;
  IeflTableData* data;

  (void)ev;
  if (!ih || !iupObjectCheck(ih))
    return;
  data = IEFL_TABLE_DATA(ih);
  if (data && !data->colsync_job)
    data->colsync_job = ecore_job_add(eflTableSyncColumnsJob, ih);
}

static void eflTableVirtualScrollCallback(void* cb_data, Evas_Object* obj, void* event_info)
{
  Ihandle* ih = (Ihandle*)cb_data;
  IeflTableData* data;

  (void)obj;
  (void)event_info;

  if (!ih || !iupObjectCheck(ih))
    return;

  data = IEFL_TABLE_DATA(ih);
  if (!data)
    return;

  if (!data->scroll_job)
    data->scroll_job = ecore_job_add(eflTableScrollJobCallback, ih);

  eflTableSyncHeader(data);
  iupTableNotifyScroll(ih);
}


static void eflTableRebuildVirtualCells(Ihandle* ih)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  Evas_Object* table;
  int num_col = ih->data->num_col;
  int num_lin = ih->data->num_lin;
  int visible_rows;
  int row_height;
  int lin, col;
  int col_width;
  char* text;
  Evas_Object* bg;
  Evas_Object* label;
  sIFnii value_cb;

  if (!data || !data->table)
    return;

  table = data->table;

  if (num_col <= 0)
    return;

  row_height = data->row_height > 0 ? data->row_height : DEFAULT_ROW_HEIGHT;

  {
    int screen_width = 0, screen_height = 0;
    iupdrvGetScreenSize(&screen_width, &screen_height);
    if (screen_height > 0)
      visible_rows = screen_height / row_height + 5;
    else
      visible_rows = 50;
  }

  if (visible_rows > num_lin)
    visible_rows = num_lin;

  if (!data->col_widths)
  {
    data->col_widths = (int*)calloc(num_col, sizeof(int));
    for (col = 0; col < num_col; col++)
    {
      if (eflTableColHasExplicitWidth(ih, col + 1))
      {
        char name[50];
        char* width_str;
        int width = DEFAULT_COL_WIDTH;

        snprintf(name, sizeof(name), "RASTERWIDTH%d", col + 1);
        width_str = iupAttribGet(ih, name);
        if (!width_str)
        {
          snprintf(name, sizeof(name), "WIDTH%d", col + 1);
          width_str = iupAttribGet(ih, name);
        }

        if (width_str && iupStrToInt(width_str, &width) && width > 0)
          data->col_widths[col] = width;
        else
          data->col_widths[col] = DEFAULT_COL_WIDTH;
      }
      else
        data->col_widths[col] = eflTableCalculateColumnWidth(ih, col + 1);
    }
  }

  data->header_labels = (Evas_Object**)calloc(num_col, sizeof(Evas_Object*));
  data->header_bgs = (Evas_Object**)calloc(num_col, sizeof(Evas_Object*));
  data->alloc_num_col = num_col;

  for (col = 0; col < num_col; col++)
  {
    char name[50];
    unsigned char bg_r, bg_g, bg_b;
    int is_last_col = (col == num_col - 1);
    int should_stretch = is_last_col && ih->data->stretch_last && !eflTableColHasExplicitWidth(ih, col + 1);

    snprintf(name, sizeof(name), "COLTITLE%d", col + 1);
    text = iupAttribGet(ih, name);
    if (!text)
    {
      snprintf(name, sizeof(name), "Col %d", col + 1);
      text = name;
    }

    col_width = data->col_widths[col];

    bg = efl_add(EFL_CANVAS_RECTANGLE_CLASS, evas_object_evas_get(table));
    eflTableGetCellBgColor(ih, 0, col + 1, &bg_r, &bg_g, &bg_b);
    efl_gfx_color_set(bg, bg_r, bg_g, bg_b, 255);
    efl_gfx_hint_size_min_set(bg, EINA_SIZE2D(col_width, data->header_height));
    efl_gfx_hint_weight_set(bg, should_stretch ? EVAS_HINT_EXPAND : 0.0, 0.0);
    efl_gfx_hint_align_set(bg, EVAS_HINT_FILL, EVAS_HINT_FILL);
    efl_gfx_entity_visible_set(bg, EINA_TRUE);
    elm_table_pack(data->header_table, bg, col, 0, 1, 1);
    data->header_bgs[col] = bg;

    label = eflTableCreateCellWidget(ih, data->header_table, text, 1, 0, col + 1);
    efl_gfx_hint_size_min_set(label, EINA_SIZE2D(col_width, data->header_height));
    efl_gfx_hint_weight_set(label, should_stretch ? EVAS_HINT_EXPAND : 0.0, 0.0);
    elm_table_pack(data->header_table, label, col, 0, 1, 1);
    data->header_labels[col] = label;
    efl_event_callback_add(label, EFL_EVENT_POINTER_DOWN, eflTableHeaderClickCallback, ih);
    efl_event_callback_add(label, EFL_EVENT_POINTER_MOVE, eflTableDragPointerMove, ih);
    efl_event_callback_add(label, EFL_EVENT_POINTER_UP, eflTableDragPointerUp, ih);
  }

  if (num_lin <= 0)
    return;

  data->cell_labels = (Evas_Object**)calloc(visible_rows * num_col, sizeof(Evas_Object*));
  data->cell_bgs = (Evas_Object**)calloc(visible_rows * num_col, sizeof(Evas_Object*));
  if (ih->data->show_image)
  {
    data->cell_images = (Evas_Object**)calloc(visible_rows * num_col, sizeof(Evas_Object*));
    data->cell_containers = (Evas_Object**)calloc(visible_rows * num_col, sizeof(Evas_Object*));
  }
  data->alloc_num_lin = visible_rows;

  value_cb = (sIFnii)IupGetCallback(ih, "VALUE_CB");

  {
    Evas_Object* spacer = efl_add(EFL_CANVAS_RECTANGLE_CLASS, evas_object_evas_get(table));
    efl_gfx_color_set(spacer, 0, 0, 0, 0);
    efl_gfx_hint_size_min_set(spacer, EINA_SIZE2D(1, 0));
    efl_gfx_entity_visible_set(spacer, EINA_TRUE);
    elm_table_pack(table, spacer, 0, 1, num_col, 1);
    data->top_spacer = spacer;
  }

  {
    int should_stretch_last = ih->data->stretch_last && !eflTableColHasExplicitWidth(ih, num_col);

    for (lin = 1; lin <= visible_rows; lin++)
    {
      int table_row = lin + 1;  /* Offset by 1 for top_spacer at row 1 */
      for (col = 1; col <= num_col; col++)
      {
        int idx = (lin - 1) * num_col + (col - 1);
        unsigned char bg_r, bg_g, bg_b;
        int is_last_col = (col == num_col);
        double weight_x = (is_last_col && should_stretch_last) ? EVAS_HINT_EXPAND : 0.0;

        col_width = data->col_widths[col - 1];

        bg = efl_add(EFL_CANVAS_RECTANGLE_CLASS, evas_object_evas_get(table));
        eflTableGetCellBgColor(ih, lin, col, &bg_r, &bg_g, &bg_b);
        efl_gfx_color_set(bg, bg_r, bg_g, bg_b, 255);
        efl_gfx_hint_size_min_set(bg, EINA_SIZE2D(col_width, row_height));
        efl_gfx_hint_weight_set(bg, weight_x, 0.0);
        efl_gfx_hint_align_set(bg, EVAS_HINT_FILL, EVAS_HINT_FILL);
        efl_gfx_entity_visible_set(bg, EINA_TRUE);
        elm_table_pack(table, bg, col - 1, table_row, 1, 1);
        data->cell_bgs[idx] = bg;

        text = NULL;
        if (value_cb)
          text = value_cb(ih, lin, col);

        label = eflTableCreateCellWidget(ih, table, text, 0, lin, col);

        if (ih->data->show_image)
        {
          Evas_Object* box;
          Evas_Object* image;
          char* image_name;

          box = elm_box_add(table);
          elm_box_horizontal_set(box, EINA_TRUE);
          elm_box_padding_set(box, 4, 0);
          efl_gfx_hint_align_set(box, EVAS_HINT_FILL, EVAS_HINT_FILL);
          efl_gfx_hint_weight_set(box, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);

          image = efl_add(EFL_CANVAS_IMAGE_CLASS, box);
          efl_gfx_hint_align_set(image, 0.0, 0.5);
          efl_gfx_hint_weight_set(image, 0.0, 0.0);
          efl_gfx_entity_visible_set(image, EINA_FALSE);
          elm_box_pack_end(box, image);

          efl_gfx_hint_align_set(label, EVAS_HINT_FILL, EVAS_HINT_FILL);
          efl_gfx_hint_weight_set(label, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
          elm_box_pack_end(box, label);

          efl_gfx_hint_size_min_set(box, EINA_SIZE2D(col_width, row_height));
          efl_gfx_hint_weight_set(box, weight_x, 0.0);
          efl_gfx_entity_visible_set(box, EINA_TRUE);

          efl_event_callback_add(label, EFL_EVENT_POINTER_DOWN, eflTableCellClickCallback, ih);

          elm_table_pack(table, box, col - 1, table_row, 1, 1);
          data->cell_containers[idx] = box;
          data->cell_labels[idx] = label;
          data->cell_images[idx] = image;

          image_name = eflTableGetCellImageName(ih, lin, col);
          eflTableUpdateCellImage(ih, image, image_name);
        }
        else
        {
          efl_gfx_hint_size_min_set(label, EINA_SIZE2D(col_width, row_height));
          efl_gfx_hint_weight_set(label, weight_x, 0.0);
          efl_event_callback_add(label, EFL_EVENT_POINTER_DOWN, eflTableCellClickCallback, ih);
          elm_table_pack(table, label, col - 1, table_row, 1, 1);
          data->cell_labels[idx] = label;
        }
      }
    }
  }

  if (num_lin > visible_rows)
  {
    Evas_Coord pad_h = 0, pad_v = 0;
    int spacer_height;
    Evas_Object* spacer;
    elm_table_padding_get(table, &pad_h, &pad_v);
    spacer_height = (num_lin - visible_rows) * (row_height + pad_v);
    spacer = efl_add(EFL_CANVAS_RECTANGLE_CLASS, evas_object_evas_get(table));
    efl_gfx_color_set(spacer, 0, 0, 0, 0);
    efl_gfx_hint_size_min_set(spacer, EINA_SIZE2D(1, spacer_height));
    efl_gfx_entity_visible_set(spacer, EINA_TRUE);
    elm_table_pack(table, spacer, 0, visible_rows + 2, num_col, 1);
    data->bottom_spacer = spacer;
  }

  {
    int need_dummy = !ih->data->stretch_last || eflTableColHasExplicitWidth(ih, num_col);
    if (need_dummy)
    {
      Evas_Object* dummy;
      unsigned char bg_r, bg_g, bg_b;

      dummy = efl_add(EFL_CANVAS_RECTANGLE_CLASS, evas_object_evas_get(table));
      eflTableGetCellBgColor(ih, 0, num_col + 1, &bg_r, &bg_g, &bg_b);
      efl_gfx_color_set(dummy, bg_r, bg_g, bg_b, 255);
      efl_gfx_hint_size_min_set(dummy, EINA_SIZE2D(1, data->header_height));
      efl_gfx_hint_weight_set(dummy, EVAS_HINT_EXPAND, 0.0);
      efl_gfx_hint_align_set(dummy, EVAS_HINT_FILL, EVAS_HINT_FILL);
      efl_gfx_entity_visible_set(dummy, EINA_TRUE);
      elm_table_pack(data->header_table, dummy, num_col, 0, 1, 1);

      dummy = efl_add(EFL_CANVAS_RECTANGLE_CLASS, evas_object_evas_get(table));
      efl_gfx_color_set(dummy, bg_r, bg_g, bg_b, 255);
      efl_gfx_hint_size_min_set(dummy, EINA_SIZE2D(1, 1));
      efl_gfx_hint_weight_set(dummy, EVAS_HINT_EXPAND, 0.0);
      efl_gfx_hint_align_set(dummy, EVAS_HINT_FILL, EVAS_HINT_FILL);
      efl_gfx_entity_visible_set(dummy, EINA_TRUE);
      elm_table_pack(table, dummy, num_col, 1, 1, 1);

      for (lin = 1; lin <= visible_rows; lin++)
      {
        int table_row = lin + 1;
        dummy = efl_add(EFL_CANVAS_RECTANGLE_CLASS, evas_object_evas_get(table));
        eflTableGetCellBgColor(ih, lin, num_col + 1, &bg_r, &bg_g, &bg_b);
        efl_gfx_color_set(dummy, bg_r, bg_g, bg_b, 255);
        efl_gfx_hint_size_min_set(dummy, EINA_SIZE2D(1, row_height));
        efl_gfx_hint_weight_set(dummy, EVAS_HINT_EXPAND, 0.0);
        efl_gfx_hint_align_set(dummy, EVAS_HINT_FILL, EVAS_HINT_FILL);
        efl_gfx_entity_visible_set(dummy, EINA_TRUE);
        elm_table_pack(table, dummy, num_col, table_row, 1, 1);
      }

      if (num_lin > visible_rows)
      {
        dummy = efl_add(EFL_CANVAS_RECTANGLE_CLASS, evas_object_evas_get(table));
        efl_gfx_color_set(dummy, bg_r, bg_g, bg_b, 255);
        efl_gfx_hint_size_min_set(dummy, EINA_SIZE2D(1, 1));
        efl_gfx_hint_weight_set(dummy, EVAS_HINT_EXPAND, 0.0);
        efl_gfx_hint_align_set(dummy, EVAS_HINT_FILL, EVAS_HINT_FILL);
        efl_gfx_entity_visible_set(dummy, EINA_TRUE);
        elm_table_pack(table, dummy, num_col, visible_rows + 2, 1, 1);
      }
    }
  }

  data->first_visible_row = 1;
  data->visible_row_count = visible_rows;
}

static void eflTableUpdateVisibleRows(Ihandle* ih, int force)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  int num_col = ih->data->num_col;
  int num_lin = ih->data->num_lin;
  int first_data_row;
  int pool_row, col;
  sIFnii value_cb;
  int row_height;
  int row_pad;
  int scroll_y = 0;

  if (!data || !data->is_virtual)
    return;

  if (num_col <= 0 || num_lin <= 0)
    return;

  if (!data->cell_labels || !data->cell_bgs)
    return;

  value_cb = (sIFnii)IupGetCallback(ih, "VALUE_CB");
  row_height = data->row_height > 0 ? data->row_height : DEFAULT_ROW_HEIGHT;
  {
    Evas_Coord pad_h = 0, pad_v = 0;
    elm_table_padding_get(data->table, &pad_h, &pad_v);
    row_pad = pad_v;
  }

  if (data->scroller)
  {
    int scroll_x, rows_top = 0;
    elm_scroller_region_get(data->scroller, &scroll_x, &scroll_y, NULL, NULL);
    if (data->top_spacer)
      rows_top = efl_gfx_entity_geometry_get(data->top_spacer).y - efl_gfx_entity_geometry_get(data->table).y;
    first_data_row = (scroll_y - rows_top - row_pad) / (row_height + row_pad) + 1;
  }
  else
    first_data_row = 1;

  if (first_data_row < 1)
    first_data_row = 1;
  if (first_data_row > num_lin - data->alloc_num_lin + 1)
    first_data_row = num_lin - data->alloc_num_lin + 1;
  if (first_data_row < 1)
    first_data_row = 1;

  if (!force && first_data_row == data->first_visible_row)
    return;

  if (data->top_spacer)
  {
    int top_height = (first_data_row - 1) * (row_height + row_pad);
    efl_gfx_hint_size_min_set(data->top_spacer, EINA_SIZE2D(1, top_height));
  }
  if (data->bottom_spacer)
  {
    int bottom_height = (num_lin - first_data_row - data->alloc_num_lin + 1) * (row_height + row_pad);
    if (bottom_height < 0)
      bottom_height = 0;
    efl_gfx_hint_size_min_set(data->bottom_spacer, EINA_SIZE2D(1, bottom_height));
  }

  for (pool_row = 1; pool_row <= data->alloc_num_lin; pool_row++)
  {
    int data_row = first_data_row + pool_row - 1;
    if (data_row > num_lin)
      break;

    for (col = 1; col <= num_col; col++)
    {
      int idx = (pool_row - 1) * num_col + (col - 1);
      Evas_Object* entry = data->cell_labels[idx];
      Evas_Object* bg = data->cell_bgs[idx];
      char* text = NULL;
      unsigned char bg_r, bg_g, bg_b;

      if (!entry)
        continue;

      if (value_cb)
        text = value_cb(ih, data_row, col);

      eflTableApplyCellText(ih, entry, data_row, col, text, 0);

      if (bg)
      {
        eflTableGetCellBgColor(ih, data_row, col, &bg_r, &bg_g, &bg_b);
        if (eflTableRowSelected(ih, data_row))
          efl_gfx_color_set(bg, data->sel_r, data->sel_g, data->sel_b, 200);
        else
          efl_gfx_color_set(bg, bg_r, bg_g, bg_b, 255);
      }

      if (ih->data->show_image && data->cell_images)
      {
        Evas_Object* image_widget = data->cell_images[idx];
        char* image_name = eflTableGetCellImageName(ih, data_row, col);
        eflTableUpdateCellImage(ih, image_widget, image_name);
      }
    }
  }

  data->first_visible_row = first_data_row;
}

/****************************************************************************
 * Driver Interface
 ****************************************************************************/

static void eflTableClearCell(Ihandle* ih, int lin, int col)
{
  char name[50];
  snprintf(name, sizeof(name), "CELLVALUE%d:%d", lin, col);
  iupAttribSet(ih, name, NULL);
  iupAttribSetId2(ih, "_IUPEFL_CELLIMAGE", lin, col, NULL);
}

static int eflTableFollowPos(int cur, int pos, int delta, int count)
{
  if (cur <= 0)
    return cur;
  if (cur >= pos && !(delta < 0 && cur == pos))
    cur += delta;
  if (cur > count)
    cur = count;
  return cur;
}

IUP_SDK_API void iupdrvTableSetNumCol(Ihandle* ih, int num_col)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  int old_num_col = ih->data->num_col;

  if (num_col < 0)
    num_col = 0;

  {
    int col, lin;
    for (col = num_col + 1; col <= old_num_col; col++)
    {
      iupAttribSetId(ih, "COLTITLE", col, NULL);
      for (lin = 1; lin <= ih->data->num_lin; lin++)
        eflTableClearCell(ih, lin, col);
    }
  }

  ih->data->num_col = num_col;

  if (data)
  {
    data->selected_col = eflTableFollowPos(data->selected_col, num_col + 1, 0, num_col);
    if (data->focus_cell_col > num_col)
      data->focus_cell_col = 0;
  }

  if (data && num_col != old_num_col)
  {
    if (data->col_widths)
    {
      free(data->col_widths);
      data->col_widths = NULL;
    }

    if (num_col > 0)
    {
      int col;
      data->col_widths = (int*)calloc(num_col, sizeof(int));
      for (col = 0; col < num_col; col++)
      {
        if (eflTableColHasExplicitWidth(ih, col + 1))
        {
          char name[50];
          char* width_str;
          int width = DEFAULT_COL_WIDTH;

          snprintf(name, sizeof(name), "RASTERWIDTH%d", col + 1);
          width_str = iupAttribGet(ih, name);
          if (!width_str)
          {
            snprintf(name, sizeof(name), "WIDTH%d", col + 1);
            width_str = iupAttribGet(ih, name);
          }

          if (width_str && iupStrToInt(width_str, &width) && width > 0)
            data->col_widths[col] = width;
          else
            data->col_widths[col] = DEFAULT_COL_WIDTH;
        }
        else
          data->col_widths[col] = eflTableCalculateColumnWidth(ih, col + 1);
      }
    }

    if (ih->handle)
      eflTableRebuildCells(ih);
  }
}

IUP_SDK_API void iupdrvTableSetNumLin(Ihandle* ih, int num_lin)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  int old_num_lin = ih->data->num_lin;
  int i;

  if (num_lin < 0)
    num_lin = 0;

  for (i = num_lin + 1; i <= old_num_lin; i++)
  {
    int col;
    for (col = 1; col <= ih->data->num_col; col++)
      eflTableClearCell(ih, i, col);
  }

  ih->data->num_lin = num_lin;

  if (data && data->row_selected && data->row_selected_size > num_lin)
    memset(data->row_selected + num_lin, 0, data->row_selected_size - num_lin);

  if (data)
  {
    data->selected_lin = eflTableFollowPos(data->selected_lin, num_lin + 1, 0, num_lin);
    data->anchor_row = eflTableFollowPos(data->anchor_row, num_lin + 1, 0, num_lin);
    if (data->focus_cell_lin > num_lin)
      data->focus_cell_lin = 0;
  }

  if (!ih->handle || num_lin == old_num_lin)
    return;

  if (data && data->is_virtual)
  {
    eflTableUpdateVisibleRows(ih, 1);
  }
  else
  {
    eflTableRebuildCells(ih);
  }
}

static void eflTableRefreshStructure(Ihandle* ih)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  if (!data || !ih->handle)
    return;
  if (data->is_virtual)
    eflTableUpdateVisibleRows(ih, 1);
  else
    eflTableRefreshCells(ih);
  eflTableRefreshHeaders(ih);
}

IUP_SDK_API void iupdrvTableAddCol(Ihandle* ih, int pos)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  int focus_col = data ? data->selected_col : 0;
  iupdrvTableSetNumCol(ih, ih->data->num_col + 1);
  if (pos < ih->data->num_col)
  {
    eflTableMoveColumn(ih, ih->data->num_col, pos, 0);
    if (data)
      data->selected_col = eflTableFollowPos(focus_col, pos, 1, ih->data->num_col);
    eflTableRefreshStructure(ih);
    eflTableUpdateFocusCell(ih);
  }
}

IUP_SDK_API void iupdrvTableDelCol(Ihandle* ih, int pos)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  int focus_col = data ? data->selected_col : 0;
  if (ih->data->num_col < 1)
    return;
  if (pos < ih->data->num_col)
    eflTableMoveColumn(ih, pos, ih->data->num_col, 0);
  iupdrvTableSetNumCol(ih, ih->data->num_col - 1);
  if (data)
  {
    data->selected_col = eflTableFollowPos(focus_col, pos, -1, ih->data->num_col);
    eflTableUpdateFocusCell(ih);
  }
}

IUP_SDK_API void iupdrvTableAddLin(Ihandle* ih, int pos)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  int focus_lin = data ? data->selected_lin : 0;
  int anchor_row = data ? data->anchor_row : 0;
  char* sel;
  int lin;

  iupdrvTableSetNumLin(ih, ih->data->num_lin + 1);
  if (!data)
    return;

  if (!data->is_virtual && pos < ih->data->num_lin)
    eflTableMoveRow(ih, ih->data->num_lin, pos, 0);

  sel = data->row_selected ? eflTableSelection(ih) : NULL;
  if (sel)
  {
    for (lin = ih->data->num_lin; lin > pos; lin--)
      sel[lin - 1] = sel[lin - 2];
    sel[pos - 1] = 0;
  }

  data->selected_lin = eflTableFollowPos(focus_lin, pos, 1, ih->data->num_lin);
  data->anchor_row = eflTableFollowPos(anchor_row, pos, 1, ih->data->num_lin);
  eflTableRefreshStructure(ih);
  eflTableUpdateFocusCell(ih);
}

IUP_SDK_API void iupdrvTableDelLin(Ihandle* ih, int pos)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  int focus_lin = data ? data->selected_lin : 0;
  int anchor_row = data ? data->anchor_row : 0;
  int num_lin = ih->data->num_lin;
  int lin;

  if (num_lin < 1)
    return;

  if (data && data->row_selected)
  {
    char* sel = eflTableSelection(ih);
    for (lin = pos; lin < num_lin; lin++)
      sel[lin - 1] = sel[lin];
    sel[num_lin - 1] = 0;
  }

  if (data && !data->is_virtual && pos < num_lin)
    eflTableMoveRow(ih, pos, num_lin, 0);
  iupdrvTableSetNumLin(ih, num_lin - 1);

  if (data)
  {
    data->selected_lin = eflTableFollowPos(focus_lin, pos, -1, ih->data->num_lin);
    data->anchor_row = eflTableFollowPos(anchor_row, pos, -1, ih->data->num_lin);
    eflTableRefreshStructure(ih);
    eflTableUpdateFocusCell(ih);
  }
}

IUP_SDK_API void iupdrvTableSetCellValue(Ihandle* ih, int lin, int col, const char* value)
{
  char name[50];
  snprintf(name, sizeof(name), "CELLVALUE%d:%d", lin, col);
  iupAttribSetStr(ih, name, value);

  if (ih->handle)
    eflTableUpdateCellLabel(ih, lin, col);
}

IUP_SDK_API char* iupdrvTableGetCellValue(Ihandle* ih, int lin, int col)
{
  return eflTableGetCellText(ih, lin, col);
}

IUP_SDK_API void iupdrvTableSetCellImage(Ihandle* ih, int lin, int col, const char* image)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  int num_col = ih->data->num_col;
  int idx;

  if (!ih->handle)
    return;

  if (lin < 1 || lin > ih->data->num_lin || col < 1 || col > num_col)
    return;

  iupAttribSetStrId2(ih, "_IUPEFL_CELLIMAGE", lin, col, image);

  if (data && data->cell_images)
  {
    idx = (lin - 1) * num_col + (col - 1);
    if (idx < data->alloc_num_lin * data->alloc_num_col)
      eflTableUpdateCellImage(ih, data->cell_images[idx], image);
  }
}

IUP_SDK_API void iupdrvTableSetColTitle(Ihandle* ih, int col, const char* title)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  char name[50];

  snprintf(name, sizeof(name), "COLTITLE%d", col);
  iupAttribSetStr(ih, name, title);

  if (ih->handle && data && data->header_labels)
  {
    if (col >= 1 && col <= ih->data->num_col)
    {
      Evas_Object* label = data->header_labels[col - 1];
      if (label)
        efl_text_set(label, title ? title : "");

      if (data->col_widths && !eflTableColHasExplicitWidth(ih, col))
      {
        int width = eflTableCalculateColumnWidth(ih, col);
        if (width > data->col_widths[col - 1])
          iupdrvTableSetColWidth(ih, col, width);
      }
    }
  }
}

IUP_SDK_API char* iupdrvTableGetColTitle(Ihandle* ih, int col)
{
  char name[50];
  snprintf(name, sizeof(name), "COLTITLE%d", col);
  return iupAttribGet(ih, name);
}

IUP_SDK_API void iupdrvTableSetSortSign(Ihandle* ih, int col, int sign)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);

  if (!data || col < 1 || col > ih->data->num_col)
    return;

  data->sort_column = sign ? col : 0;
  data->sort_ascending = (sign > 0);

  eflTableUpdateSortIndicators(ih);
}

IUP_SDK_API int iupdrvTableGetSortSign(Ihandle* ih, int col)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);

  if (!data || data->sort_column != col)
    return 0;

  return data->sort_ascending ? 1 : -1;
}

IUP_SDK_API void iupdrvTableSetColWidth(Ihandle* ih, int col, int width)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  int lin;

  if (!data || !data->col_widths)
    return;

  if (col < 1 || col > ih->data->num_col)
    return;

  data->col_widths[col - 1] = width;

  if (ih->handle)
  {
    /* header label + bg both drive the column width */
    if (data->header_labels && data->header_labels[col - 1])
      efl_gfx_hint_size_min_set(data->header_labels[col - 1], EINA_SIZE2D(width, data->header_height));
    if (data->header_bgs && data->header_bgs[col - 1])
      efl_gfx_hint_size_min_set(data->header_bgs[col - 1], EINA_SIZE2D(width, data->header_height));

    {
      int max_lin = data->is_virtual ? data->alloc_num_lin : ih->data->num_lin;
      for (lin = 1; lin <= max_lin; lin++)
      {
        int idx = (lin - 1) * ih->data->num_col + (col - 1);
        Evas_Object* widget = (data->cell_containers && data->cell_containers[idx]) ?
                               data->cell_containers[idx] : (data->cell_labels ? data->cell_labels[idx] : NULL);
        if (widget)
          efl_gfx_hint_size_min_set(widget, EINA_SIZE2D(width, data->row_height));
        if (data->cell_bgs && data->cell_bgs[idx])
          efl_gfx_hint_size_min_set(data->cell_bgs[idx], EINA_SIZE2D(width, data->row_height));
      }
    }
  }
}

IUP_SDK_API int iupdrvTableGetColWidth(Ihandle* ih, int col)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);

  if (!data || !data->col_widths)
    return DEFAULT_COL_WIDTH;

  if (col < 1 || col > ih->data->num_col)
    return DEFAULT_COL_WIDTH;

  return data->col_widths[col - 1];
}

IUP_SDK_API void iupdrvTableSetFocusCell(Ihandle* ih, int lin, int col)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  int num_col = ih->data->num_col;
  int max_lin;

  if (!data)
    return;

  data->selected_lin = lin;
  data->selected_col = col;

  if (!iupStrEqualNoCase(iupAttribGetStr(ih, "SELECTIONMODE"), "NONE") && !iupTableCellsMode(ih))
  {
    eflTableSelectRow(ih, lin, 1, 1);
    data->anchor_row = lin;
  }

  max_lin = data->is_virtual ? data->alloc_num_lin : ih->data->num_lin;

  if (data->cell_bgs)
  {
    int row, c;
    for (row = 0; row < max_lin; row++)
    {
      for (c = 0; c < num_col; c++)
      {
        int idx = row * num_col + c;
        Evas_Object* cell_bg = data->cell_bgs[idx];
        if (cell_bg)
        {
          int actual_row = data->is_virtual ? (data->first_visible_row - 1 + row) : row;
          if (eflTableRowSelected(ih, actual_row + 1))
            efl_gfx_color_set(cell_bg, data->sel_r, data->sel_g, data->sel_b, 200);
          else
          {
            unsigned char r, g, b;
            eflTableGetCellBgColor(ih, actual_row + 1, c + 1, &r, &g, &b);
            efl_gfx_color_set(cell_bg, r, g, b, 255);
          }
        }
      }
    }
  }

  eflTableUpdateFocusCell(ih);

  iupdrvTableScrollToCell(ih, lin, col);
}

IUP_SDK_API void iupdrvTableGetFocusCell(Ihandle* ih, int* lin, int* col)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);

  if (!data)
  {
    *lin = 1;
    *col = 1;
    return;
  }

  *lin = data->selected_lin > 0 ? data->selected_lin : 1;
  *col = data->selected_col > 0 ? data->selected_col : 1;
}

IUP_SDK_API int iupdrvTableIsLinSelected(Ihandle* ih, int lin)
{
  if (!IEFL_TABLE_DATA(ih))
    return 0;

  return eflTableRowSelected(ih, lin);
}

IUP_SDK_API void iupdrvTableSelectLin(Ihandle* ih, int lin, int select)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  int col;

  if (!data)
    return;

  eflTableSelectRow(ih, lin, select, 0);

  for (col = 1; col <= ih->data->num_col; col++)
    eflTableSetCellBgColor(ih, lin, col);
}

IUP_SDK_API int* iupdrvTableGetSelectedLins(Ihandle* ih, int* count)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  int* lins;
  int lin, i = 0;

  *count = 0;

  if (!data || !data->row_selected || ih->data->num_lin <= 0)
    return NULL;

  lins = (int*)malloc(sizeof(int) * ih->data->num_lin);

  for (lin = 1; lin <= ih->data->num_lin; lin++)
  {
    if (eflTableRowSelected(ih, lin))
      lins[i++] = lin;
  }

  if (i == 0)
  {
    free(lins);
    return NULL;
  }

  *count = i;
  return lins;
}

static Evas_Object* eflTableCellBg(IeflTableData* data, int num_col, int lin, int col)
{
  int pool_lin = eflTablePoolRow(data, lin);
  if (!data->cell_bgs || pool_lin < 1 || col < 1 || col > num_col)
    return NULL;
  return data->cell_bgs[(pool_lin - 1) * num_col + (col - 1)];
}

static int eflTableRowStep(Ihandle* ih, IeflTableData* data, int* ref_lin, int* ref_top)
{
  int num_col = ih->data->num_col;
  int first = data->is_virtual ? data->first_visible_row : 1;
  Evas_Object* a = eflTableCellBg(data, num_col, first, 1);
  Evas_Object* b = eflTableCellBg(data, num_col, first + 1, 1);
  Eina_Rect tg = efl_gfx_entity_geometry_get(data->table);
  Eina_Rect ga;

  if (!a)
    return 0;

  if (data->is_virtual)
  {
    Evas_Coord pad_h = 0, pad_v = 0;
    elm_table_padding_get(data->table, &pad_h, &pad_v);
    *ref_lin = 1;
    *ref_top = pad_v;
    if (data->top_spacer)
      *ref_top += efl_gfx_entity_geometry_get(data->top_spacer).y - tg.y;
    return (data->row_height > 0 ? data->row_height : DEFAULT_ROW_HEIGHT) + pad_v;
  }

  ga = efl_gfx_entity_geometry_get(a);
  *ref_lin = first;
  *ref_top = ga.y - tg.y;

  if (b)
  {
    Eina_Rect gb = efl_gfx_entity_geometry_get(b);
    if (gb.y > ga.y)
      return gb.y - ga.y;
  }
  return ga.h;
}

static int eflTablePageStep(Ihandle* ih, IeflTableData* data)
{
  int ref_lin = 0, ref_top = 0, rh = 0, lines;
  int step = eflTableRowStep(ih, data, &ref_lin, &ref_top);

  if (step <= 0 || !data->scroller)
    return 1;

  elm_scroller_region_get(data->scroller, NULL, NULL, NULL, &rh);
  lines = rh / step;
  return lines > 1 ? lines - 1 : 1;
}

static int eflTableColLeft(Ihandle* ih, IeflTableData* data, int col, int* width)
{
  int num_col = ih->data->num_col;
  int first = data->is_virtual ? data->first_visible_row : 1;
  Evas_Object* bg = eflTableCellBg(data, num_col, first, col);
  Eina_Rect tg = efl_gfx_entity_geometry_get(data->table);
  Eina_Rect g;

  if (!bg)
    return -1;
  g = efl_gfx_entity_geometry_get(bg);
  *width = g.w;
  return g.x - tg.x;
}

static void eflTableShowRegion(IeflTableData* data, int x, int y, int set_x, int set_y)
{
  int rx, ry, rw, rh;
  elm_scroller_region_get(data->scroller, &rx, &ry, &rw, &rh);
  if (set_x)
    rx = x < 0 ? 0 : x;
  if (set_y)
    ry = y < 0 ? 0 : y;
  elm_scroller_region_show(data->scroller, rx, ry, rw, rh);
}

IUP_SDK_API void iupdrvTableGetOrigin(Ihandle* ih, int* lin, int* col)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  int num_col = ih->data->num_col;
  int num_lin = ih->data->num_lin;
  int ref_lin = 0, ref_top = 0, step, rx, ry, rw, rh, c, offset;

  *lin = 0;
  *col = 0;
  if (!data || !data->scroller || !data->table || !data->cell_bgs || num_col < 1 || num_lin < 1)
    return;

  step = eflTableRowStep(ih, data, &ref_lin, &ref_top);
  if (step <= 0)
    return;

  elm_scroller_region_get(data->scroller, &rx, &ry, &rw, &rh);

  offset = ry - ref_top;
  *lin = ref_lin + (offset >= 0 ? offset / step : -((-offset + step - 1) / step));
  if (*lin < 1)
    *lin = 1;
  if (*lin > num_lin)
    *lin = num_lin;

  *col = num_col;
  for (c = 1; c <= num_col; c++)
  {
    int w = 0;
    int x = eflTableColLeft(ih, data, c, &w);
    if (x >= 0 && x + w > rx)
    {
      *col = c;
      break;
    }
  }
}

static void eflTableApplyOrigin(Ihandle* ih, int lin, int col)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  int ref_lin = 0, ref_top = 0, step, x = 0, y = 0, w = 0;
  int set_y = 0, set_x = 0;

  if (!data || !data->scroller || !data->table)
    return;

  evas_smart_objects_calculate(evas_object_evas_get(data->scroller));

  step = eflTableRowStep(ih, data, &ref_lin, &ref_top);
  if (lin > 0 && lin <= ih->data->num_lin && step > 0)
  {
    y = ref_top + (lin - ref_lin) * step;
    set_y = 1;
  }
  if (col > 0 && col <= ih->data->num_col)
  {
    x = eflTableColLeft(ih, data, col, &w);
    set_x = x >= 0;
  }

  if (set_x || set_y)
    eflTableShowRegion(data, x, y, set_x, set_y);
}

static void eflTableApplyShow(Ihandle* ih, int lin, int col)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  int ref_lin = 0, ref_top = 0, step, x, y, w = 0, rx, ry, rw, rh;
  int set_x = 0, set_y = 0;

  if (!data || !data->scroller || !data->table)
    return;

  evas_smart_objects_calculate(evas_object_evas_get(data->scroller));

  elm_scroller_region_get(data->scroller, &rx, &ry, &rw, &rh);

  step = eflTableRowStep(ih, data, &ref_lin, &ref_top);
  if (lin > 0 && lin <= ih->data->num_lin && step > 0)
  {
    y = ref_top + (lin - ref_lin) * step;
    if (y < ry)
      set_y = 1;
    else if (y + step > ry + rh)
    {
      y = y + step - rh;
      set_y = 1;
    }
  }
  else
    y = ry;

  x = (col > 0 && col <= ih->data->num_col) ? eflTableColLeft(ih, data, col, &w) : -1;
  if (x >= 0)
  {
    if (x < rx)
      set_x = 1;
    else if (x + w > rx + rw)
    {
      x = x + w - rw;
      set_x = 1;
    }
  }

  if (set_x || set_y)
    eflTableShowRegion(data, x, y, set_x, set_y);
}

static int eflTableLaidOut(Ihandle* ih)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  int ref_lin = 0, ref_top = 0;
  if (!data || !data->scroller || !data->table)
    return 0;
  if (efl_gfx_entity_geometry_get(data->scroller).h <= 0)
    return 0;
  return eflTableRowStep(ih, data, &ref_lin, &ref_top) > 0;
}

static void eflTableRenderPost(void* cb_data, Evas* evas, void* event_info)
{
  Ihandle* ih = (Ihandle*)cb_data;
  int lin, col;
  (void)event_info;

  if (!iupObjectCheck(ih) || !eflTableLaidOut(ih))
    return;

  evas_event_callback_del_full(evas, EVAS_CALLBACK_RENDER_POST, eflTableRenderPost, ih);
  iupAttribSet(ih, "_IUPEFL_TABLE_RENDER_POST", NULL);

  if (iupStrToIntInt(iupAttribGet(ih, "_IUPEFL_TABLE_SHOW"), &lin, &col, ':') == 2)
    eflTableApplyShow(ih, lin, col);
  if (iupStrToIntInt(iupAttribGet(ih, "_IUPEFL_TABLE_ORIGIN"), &lin, &col, ':') == 2)
    eflTableApplyOrigin(ih, lin, col);
  iupAttribSet(ih, "_IUPEFL_TABLE_SHOW", NULL);
  iupAttribSet(ih, "_IUPEFL_TABLE_ORIGIN", NULL);

  if (iupAttribGet(ih, "_IUPTABLE_SCROLL_PENDING"))
    iupTableScrollDone(ih);
}

static void eflTableDropPending(Ihandle* ih)
{
  iupAttribSet(ih, "_IUPEFL_TABLE_SHOW", NULL);
  iupAttribSet(ih, "_IUPEFL_TABLE_ORIGIN", NULL);
  iupAttribSet(ih, "_IUPTABLE_SCROLL_PENDING", NULL);
}

static void eflTableDefer(Ihandle* ih)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);

  if (iupAttribGet(ih, "_IUPTABLE_IGNORE_SCROLL"))
    iupAttribSet(ih, "_IUPTABLE_SCROLL_PENDING", "1");

  if (data && data->scroller && !iupAttribGet(ih, "_IUPEFL_TABLE_RENDER_POST"))
  {
    evas_event_callback_add(evas_object_evas_get(data->scroller), EVAS_CALLBACK_RENDER_POST, eflTableRenderPost, ih);
    iupAttribSet(ih, "_IUPEFL_TABLE_RENDER_POST", "1");
  }
}

IUP_SDK_API void iupdrvTableScrollToCell(Ihandle* ih, int lin, int col)
{
  if (!eflTableLaidOut(ih))
  {
    iupAttribSetStrf(ih, "_IUPEFL_TABLE_SHOW", "%d:%d", lin, col);
    eflTableDefer(ih);
    return;
  }
  eflTableDropPending(ih);
  eflTableApplyShow(ih, lin, col);
}

IUP_SDK_API void iupdrvTableSetOrigin(Ihandle* ih, int lin, int col)
{
  if (!eflTableLaidOut(ih))
  {
    int old_lin = 0, old_col = 0;
    iupStrToIntInt(iupAttribGet(ih, "_IUPEFL_TABLE_ORIGIN"), &old_lin, &old_col, ':');
    iupAttribSetStrf(ih, "_IUPEFL_TABLE_ORIGIN", "%d:%d", lin ? lin : old_lin, col ? col : old_col);
    eflTableDefer(ih);
    return;
  }
  eflTableDropPending(ih);
  eflTableApplyOrigin(ih, lin, col);
}

IUP_SDK_API void iupdrvTableRedraw(Ihandle* ih)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  int lin, col;
  int num_col = ih->data->num_col;
  int num_lin = ih->data->num_lin;

  if (!data)
    return;

  if (data->is_virtual)
  {
    eflTableUpdateVisibleRows(ih, 1);
    return;
  }

  if (!data->cell_labels)
    return;

  for (lin = 1; lin <= num_lin; lin++)
  {
    for (col = 1; col <= num_col; col++)
      eflTableUpdateCellLabel(ih, lin, col);
  }
}

IUP_SDK_API void iupdrvTableUpdateCellStyle(Ihandle* ih, int lin, int col)
{
  int c;

  if (lin < 1)
  {
    iupdrvTableRedraw(ih);
    return;
  }

  for (c = (col > 0 ? col : 1); c <= (col > 0 ? col : ih->data->num_col); c++)
    eflTableUpdateCellLabel(ih, lin, c);
}

IUP_SDK_API void iupdrvTableSetShowGrid(Ihandle* ih, int show)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);

  if (!data || !data->table)
    return;

  /* Use table padding to simulate grid lines */
  if (show)
  {
    elm_table_padding_set(data->table, 1, 1);
    elm_table_padding_set(data->header_table, 1, 0);
  }
  else
  {
    elm_table_padding_set(data->table, 0, 0);
    elm_table_padding_set(data->header_table, 0, 0);
  }

  eflTableUpdateVisibleRows(ih, 1);
}

IUP_SDK_API int iupdrvTableGetRowHeight(Ihandle* ih)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  return data ? data->row_height : DEFAULT_ROW_HEIGHT;
}

IUP_SDK_API int iupdrvTableGetHeaderHeight(Ihandle* ih)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  return data ? data->header_height : DEFAULT_HEADER_HEIGHT;
}

IUP_SDK_API void iupdrvTableAddBorders(Ihandle* ih, int* w, int* h)
{
  int sb = iupdrvGetScrollbarSize();
  int visiblelines;
  int grid_padding = 0;

  *w += sb + 2;

  *h += 2;

  if (iupAttribGetBoolean(ih, "SHOWGRID"))
  {
    visiblelines = iupAttribGetInt(ih, "VISIBLELINES");
    if (visiblelines > 0)
      grid_padding = visiblelines;  /* 1px between header and each visible row */
    else
    {
      grid_padding = ih->data->num_lin;
      if (grid_padding > 15)
        grid_padding = 15;
    }

    *h += grid_padding;
  }
}

static void eflTableKeyDownCallback(void* data, const Efl_Event* ev)
{
  Ihandle* ih = (Ihandle*)data;
  IeflTableData* table_data = IEFL_TABLE_DATA(ih);
  Efl_Input_Key* key_ev = ev->info;
  const char* keyname;
  int lin, col;
  int new_lin, new_col;
  IFnii enteritem_cb;
  int key = 0;
  int is_editing;

  keyname = efl_input_key_name_get(key_ev);

  if (!table_data || !keyname || efl_input_processed_get(key_ev))
    return;

  is_editing = (table_data->editing_lin > 0);

  lin = table_data->selected_lin > 0 ? table_data->selected_lin : 1;
  col = table_data->selected_col > 0 ? table_data->selected_col : 1;
  new_lin = lin;
  new_col = col;

  if (!is_editing && iupTableCellsMode(ih))
  {
    int shift = efl_input_modifier_enabled_get(key_ev, EFL_INPUT_MODIFIER_SHIFT, NULL);
    int ctrl = efl_input_modifier_enabled_get(key_ev, EFL_INPUT_MODIFIER_CONTROL, NULL);
    int dlin = 0, dcol = 0;

    if (shift && !strcmp(keyname, "Up")) dlin = -1;
    else if (shift && !strcmp(keyname, "Down")) dlin = 1;
    else if (shift && !strcmp(keyname, "Left")) dcol = -1;
    else if (shift && !strcmp(keyname, "Right")) dcol = 1;

    if (dlin || dcol)
    {
      iupTableCellsExtendBy(ih, dlin, dcol);
      efl_input_processed_set(key_ev, EINA_TRUE);
      return;
    }
    if (ctrl && (!strcmp(keyname, "a") || !strcmp(keyname, "A")))
    {
      iupTableCellsSelectAll(ih);
      efl_input_processed_set(key_ev, EINA_TRUE);
      return;
    }
  }

  if (!strcmp(keyname, "Up"))
  {
    key = K_UP;
    if (!is_editing && lin > 1)
      new_lin = lin - 1;
  }
  else if (!strcmp(keyname, "Down"))
  {
    key = K_DOWN;
    if (!is_editing && lin < ih->data->num_lin)
      new_lin = lin + 1;
  }
  else if (!strcmp(keyname, "Left"))
  {
    key = K_LEFT;
    if (!is_editing && col > 1)
      new_col = col - 1;
  }
  else if (!strcmp(keyname, "Right"))
  {
    key = K_RIGHT;
    if (!is_editing && col < ih->data->num_col)
      new_col = col + 1;
  }
  else if (!strcmp(keyname, "Return") || !strcmp(keyname, "KP_Enter"))
  {
    key = K_CR;
    if (!is_editing && eflTableIsCellEditable(ih, col))
    {
      efl_input_processed_set(key_ev, EINA_TRUE);
      eflTableStartCellEdit(ih, lin, col);
      return;
    }
  }
  else if (!strcmp(keyname, "Escape"))
  {
    key = K_ESC;
    if (is_editing)
    {
      efl_input_processed_set(key_ev, EINA_TRUE);
      eflTableEndCellEdit(ih, 0);
      return;
    }
  }
  else if (!strcmp(keyname, "F2"))
  {
    key = K_F2;
    if (!is_editing && eflTableIsCellEditable(ih, col))
    {
      efl_input_processed_set(key_ev, EINA_TRUE);
      eflTableStartCellEdit(ih, lin, col);
      return;
    }
  }
  else if (!strcmp(keyname, "Home"))
  {
    key = K_HOME;
    if (!is_editing)
      new_col = 1;
  }
  else if (!strcmp(keyname, "End"))
  {
    key = K_END;
    if (!is_editing)
      new_col = ih->data->num_col;
  }
  else if (!strcmp(keyname, "Prior"))
  {
    key = K_PGUP;
    if (!is_editing)
    {
      new_lin = lin - eflTablePageStep(ih, table_data);
      if (new_lin < 1)
        new_lin = 1;
    }
  }
  else if (!strcmp(keyname, "Next"))
  {
    key = K_PGDN;
    if (!is_editing)
    {
      new_lin = lin + eflTablePageStep(ih, table_data);
      if (new_lin > ih->data->num_lin)
        new_lin = ih->data->num_lin;
    }
  }
  else if ((!strcmp(keyname, "c") || !strcmp(keyname, "C")) &&
           efl_input_modifier_enabled_get(key_ev, EFL_INPUT_MODIFIER_CONTROL, NULL))
  {
    key = K_cC;
    if (!is_editing)
    {
      char* value = eflTableGetCellText(ih, lin, col);
      if (value && *value)
        IupStoreGlobal("CLIPBOARD", value);
      efl_input_processed_set(key_ev, EINA_TRUE);
    }
  }
  else if ((!strcmp(keyname, "v") || !strcmp(keyname, "V")) &&
           efl_input_modifier_enabled_get(key_ev, EFL_INPUT_MODIFIER_CONTROL, NULL))
  {
    key = K_cV;
    if (!is_editing && !table_data->is_virtual && eflTableIsCellEditable(ih, col))
    {
      const char* text = IupGetGlobal("CLIPBOARD");
      if (text && *text)
      {
        IFnii valuechanged_cb;

        iupdrvTableSetCellValue(ih, lin, col, text);

        valuechanged_cb = (IFnii)IupGetCallback(ih, "VALUECHANGED_CB");
        if (valuechanged_cb)
          valuechanged_cb(ih, lin, col);
      }
      efl_input_processed_set(key_ev, EINA_TRUE);
    }
  }

  /* Mark navigation keys as handled to prevent EFL focus navigation */
  if (key == K_UP || key == K_DOWN || key == K_LEFT || key == K_RIGHT ||
      key == K_HOME || key == K_END || key == K_PGUP || key == K_PGDN)
  {
    efl_input_processed_set(key_ev, EINA_TRUE);
  }

  if (new_lin != lin || new_col != col)
  {
    iupdrvTableSetFocusCell(ih, new_lin, new_col);
    iupTableCellsCollapse(ih);

    enteritem_cb = (IFnii)IupGetCallback(ih, "ENTERITEM_CB");
    if (enteritem_cb)
      enteritem_cb(ih, new_lin, new_col);
  }
}

static Evas_Object* eflTableCreateBox(IeflTableData* data, Evas_Object* parent)
{
  Evas_Object* box = elm_box_add(parent);
  Evas_Object* hs;
  Evas_Object* ht;

  if (!box)
    return NULL;

  elm_box_horizontal_set(box, EINA_FALSE);
  elm_box_padding_set(box, 0, 0);
  efl_gfx_hint_weight_set(box, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
  efl_gfx_hint_align_set(box, EVAS_HINT_FILL, EVAS_HINT_FILL);

  hs = elm_scroller_add(box);
  elm_scroller_policy_set(hs, ELM_SCROLLER_POLICY_OFF, ELM_SCROLLER_POLICY_OFF);
  elm_scroller_bounce_set(hs, EINA_FALSE, EINA_FALSE);
  elm_scroller_movement_block_set(hs, ELM_SCROLLER_MOVEMENT_BLOCK_HORIZONTAL | ELM_SCROLLER_MOVEMENT_BLOCK_VERTICAL);
  elm_scroller_wheel_disabled_set(hs, EINA_TRUE);
  elm_scroller_content_min_limit(hs, EINA_FALSE, EINA_TRUE);
  elm_object_focus_allow_set(hs, EINA_FALSE);
  efl_gfx_hint_weight_set(hs, EVAS_HINT_EXPAND, 0.0);
  efl_gfx_hint_align_set(hs, EVAS_HINT_FILL, 0.0);

  ht = elm_table_add(hs);
  elm_table_homogeneous_set(ht, EINA_FALSE);
  efl_gfx_hint_weight_set(ht, EVAS_HINT_EXPAND, 0.0);
  efl_gfx_hint_align_set(ht, EVAS_HINT_FILL, 0.0);
  efl_gfx_entity_visible_set(ht, EINA_TRUE);
  elm_object_content_set(hs, ht);

  elm_box_pack_end(box, hs);
  efl_gfx_entity_visible_set(hs, EINA_TRUE);

  data->box = box;
  data->header_scroller = hs;
  data->header_table = ht;
  return box;
}

static int eflTableMapMethod(Ihandle* ih)
{
  Evas_Object* parent;
  Evas_Object* scroller;
  Evas_Object* table;
  IeflTableData* data;
  int is_virtual;

  parent = iupeflGetParentWidget(ih);
  if (!parent)
    return IUP_ERROR;

  data = (IeflTableData*)calloc(1, sizeof(IeflTableData));
  if (!data)
    return IUP_ERROR;

  ih->data->native_data = data;

  data->header_height = DEFAULT_HEADER_HEIGHT;
  data->row_height = DEFAULT_ROW_HEIGHT;
  data->selected_lin = 0;
  data->selected_col = 0;
  data->sort_column = 0;
  data->sort_ascending = 1;

  is_virtual = iupAttribGetBoolean(ih, "VIRTUALMODE");
  data->is_virtual = is_virtual;

  {
    char* hlcolor = IupGetGlobal("TXTHLCOLOR");
    if (hlcolor)
      iupStrToRGB(hlcolor, &data->sel_r, &data->sel_g, &data->sel_b);
    else
    {
      data->sel_r = 51;
      data->sel_g = 102;
      data->sel_b = 153;
    }
  }

  if (is_virtual)
  {
    /*
     * Layout: scroller -> table -> [top_spacer, header, visible_cells, bottom_spacer]
     */
    if (!eflTableCreateBox(data, parent))
    {
      free(data);
      ih->data->native_data = NULL;
      return IUP_ERROR;
    }

    scroller = elm_scroller_add(data->box);
    if (!scroller)
    {
      efl_del(data->box);
      free(data);
      ih->data->native_data = NULL;
      return IUP_ERROR;
    }

    elm_scroller_policy_set(scroller, ELM_SCROLLER_POLICY_AUTO, ELM_SCROLLER_POLICY_AUTO);
    efl_gfx_hint_weight_set(scroller, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
    efl_gfx_hint_align_set(scroller, EVAS_HINT_FILL, EVAS_HINT_FILL);

    elm_object_focus_allow_set(scroller, EINA_TRUE);
    iupeflKeySetTarget(scroller, ih);
    efl_event_callback_add(scroller, EFL_EVENT_KEY_DOWN, iupeflKeyDownEvent, ih);
    efl_event_callback_add(scroller, EFL_EVENT_KEY_DOWN, eflTableKeyDownCallback, ih);
    efl_event_callback_add(scroller, EFL_GFX_ENTITY_EVENT_SIZE_CHANGED, eflTableResizeCallback, ih);
    evas_object_smart_callback_add(scroller, "focused", eflTableFocusInCallback, ih);
    evas_object_smart_callback_add(scroller, "unfocused", eflTableFocusOutCallback, ih);
    evas_object_smart_callback_add(scroller, "scroll", eflTableVirtualScrollCallback, ih);

    data->scroller = scroller;

    table = elm_table_add(scroller);
    if (!table)
    {
      efl_del(data->box);
      free(data);
      ih->data->native_data = NULL;
      return IUP_ERROR;
    }

    elm_table_homogeneous_set(table, EINA_FALSE);

    if (iupAttribGetBoolean(ih, "SHOWGRID"))
    {
      elm_table_padding_set(table, 1, 1);
      elm_table_padding_set(data->header_table, 1, 0);
    }
    else
      elm_table_padding_set(table, 0, 0);

    efl_gfx_hint_weight_set(table, EVAS_HINT_EXPAND, 0.0);
    efl_gfx_hint_align_set(table, EVAS_HINT_FILL, 0.0);
    efl_gfx_entity_visible_set(table, EINA_TRUE);

    data->table = table;
    elm_object_tree_focus_allow_set(table, EINA_FALSE);

    elm_object_content_set(scroller, table);

    data->focus_cell_lin = 0;
    data->focus_cell_col = 0;

    elm_box_pack_end(data->box, scroller);
    efl_event_callback_add(table, EFL_GFX_ENTITY_EVENT_SIZE_CHANGED, eflTableColumnsChanged, ih);
    efl_event_callback_add(data->header_table, EFL_GFX_ENTITY_EVENT_SIZE_CHANGED, eflTableColumnsChanged, ih);
    ih->handle = (void*)data->box;
    iupAttribSet(ih, "_IUPEFL_ENTRY", (char*)scroller);

    iupeflAddToParent(ih);
    efl_gfx_entity_visible_set(scroller, EINA_TRUE);
    efl_gfx_entity_visible_set(data->box, EINA_TRUE);

    data->first_visible_row = 1;
    data->visible_row_count = 0;
    data->top_spacer = NULL;
    data->bottom_spacer = NULL;

    eflTableRebuildVirtualCells(ih);
  }
  else
  {
    if (!eflTableCreateBox(data, parent))
    {
      free(data);
      ih->data->native_data = NULL;
      return IUP_ERROR;
    }

    scroller = elm_scroller_add(data->box);
    if (!scroller)
    {
      efl_del(data->box);
      free(data);
      ih->data->native_data = NULL;
      return IUP_ERROR;
    }

    elm_scroller_policy_set(scroller, ELM_SCROLLER_POLICY_AUTO, ELM_SCROLLER_POLICY_AUTO);
    efl_gfx_hint_weight_set(scroller, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
    efl_gfx_hint_align_set(scroller, EVAS_HINT_FILL, EVAS_HINT_FILL);

    elm_object_focus_allow_set(scroller, EINA_TRUE);
    iupeflKeySetTarget(scroller, ih);
    efl_event_callback_add(scroller, EFL_EVENT_KEY_DOWN, iupeflKeyDownEvent, ih);
    efl_event_callback_add(scroller, EFL_EVENT_KEY_DOWN, eflTableKeyDownCallback, ih);
    efl_event_callback_add(scroller, EFL_GFX_ENTITY_EVENT_SIZE_CHANGED, eflTableResizeCallback, ih);
    evas_object_smart_callback_add(scroller, "focused", eflTableFocusInCallback, ih);
    evas_object_smart_callback_add(scroller, "unfocused", eflTableFocusOutCallback, ih);
    evas_object_smart_callback_add(scroller, "scroll", eflTableVirtualScrollCallback, ih);

    data->scroller = scroller;

    table = elm_table_add(scroller);
    if (!table)
    {
      efl_del(data->box);
      free(data);
      ih->data->native_data = NULL;
      return IUP_ERROR;
    }

    elm_table_homogeneous_set(table, EINA_FALSE);

    if (iupAttribGetBoolean(ih, "SHOWGRID"))
    {
      elm_table_padding_set(table, 1, 1);
      elm_table_padding_set(data->header_table, 1, 0);
    }
    else
      elm_table_padding_set(table, 0, 0);

    efl_gfx_hint_weight_set(table, EVAS_HINT_EXPAND, 0.0);
    efl_gfx_hint_align_set(table, EVAS_HINT_FILL, 0.0);
    efl_gfx_entity_visible_set(table, EINA_TRUE);

    data->table = table;
    elm_object_tree_focus_allow_set(table, EINA_FALSE);

    elm_object_content_set(scroller, table);

    data->focus_cell_lin = 0;
    data->focus_cell_col = 0;

    elm_box_pack_end(data->box, scroller);
    efl_event_callback_add(table, EFL_GFX_ENTITY_EVENT_SIZE_CHANGED, eflTableColumnsChanged, ih);
    efl_event_callback_add(data->header_table, EFL_GFX_ENTITY_EVENT_SIZE_CHANGED, eflTableColumnsChanged, ih);
    ih->handle = (void*)data->box;
    iupAttribSet(ih, "_IUPEFL_ENTRY", (char*)scroller);

    iupeflAddToParent(ih);
    efl_gfx_entity_visible_set(scroller, EINA_TRUE);
    efl_gfx_entity_visible_set(data->box, EINA_TRUE);

    eflTableRebuildCells(ih);
  }

  {
    char* focuscell = iupAttribGet(ih, "FOCUSCELL");
    if (focuscell)
    {
      int lin = 0, col = 0;
      if (iupStrToIntInt(focuscell, &lin, &col, ':') == 2)
      {
        if (lin >= 1 && lin <= ih->data->num_lin &&
            col >= 1 && col <= ih->data->num_col)
        {
          iupdrvTableSetFocusCell(ih, lin, col);

          if (!iupAttribGet(ih, "_IUP_EFL_FOCUSRECT_JOB"))
          {
            Ecore_Job* job = ecore_job_add(eflTableFocusRectJob, ih);
            iupAttribSet(ih, "_IUP_EFL_FOCUSRECT_JOB", (char*)job);
          }
        }
      }
    }
  }

  return IUP_NOERROR;
}

static void eflTableUnMapMethod(Ihandle* ih)
{
  IeflTableData* data = IEFL_TABLE_DATA(ih);
  Ecore_Job* job = (Ecore_Job*)iupAttribGet(ih, "_IUP_EFL_FOCUSRECT_JOB");

  if (iupAttribGet(ih, "_IUPEFL_TABLE_RENDER_POST") && data && data->scroller)
  {
    evas_event_callback_del_full(evas_object_evas_get(data->scroller), EVAS_CALLBACK_RENDER_POST, eflTableRenderPost, ih);
    iupAttribSet(ih, "_IUPEFL_TABLE_RENDER_POST", NULL);
  }

  if (job)
  {
    ecore_job_del(job);
    iupAttribSet(ih, "_IUP_EFL_FOCUSRECT_JOB", NULL);
  }

  if (data)
  {
    if (data->editing_lin > 0)
    {
      data->editing_lin = 0;
      data->editing_col = 0;
    }

    if (data->original_value)
    {
      free(data->original_value);
      data->original_value = NULL;
    }

    if (data->scroll_job)
    {
      ecore_job_del(data->scroll_job);
      data->scroll_job = NULL;
    }
    if (data->colsync_job)
    {
      ecore_job_del(data->colsync_job);
      data->colsync_job = NULL;
    }

    eflTableClearCells(ih);

    if (data->col_widths)
    {
      free(data->col_widths);
      data->col_widths = NULL;
    }

    if (data->row_selected)
    {
      free(data->row_selected);
      data->row_selected = NULL;
      data->row_selected_size = 0;
    }

    if (data->scroller)
    {
      efl_event_callback_del(data->scroller, EFL_EVENT_KEY_DOWN, iupeflKeyDownEvent, ih);
      efl_event_callback_del(data->scroller, EFL_EVENT_KEY_DOWN, eflTableKeyDownCallback, ih);
      efl_event_callback_del(data->scroller, EFL_GFX_ENTITY_EVENT_SIZE_CHANGED, eflTableResizeCallback, ih);
      evas_object_smart_callback_del(data->scroller, "focused", eflTableFocusInCallback);
      evas_object_smart_callback_del(data->scroller, "unfocused", eflTableFocusOutCallback);
      evas_object_smart_callback_del(data->scroller, "scroll", eflTableVirtualScrollCallback);
      iupAttribSet(ih, "_IUPEFL_ENTRY", NULL);
      efl_del(data->box);
      data->box = NULL;
      data->header_scroller = NULL;
      data->header_table = NULL;
      data->scroller = NULL;
      data->table = NULL;
      data->top_spacer = NULL;
      data->bottom_spacer = NULL;
    }

    free(data);
    ih->data->native_data = NULL;
  }

  ih->handle = NULL;

}

static void eflTableLayoutUpdateMethod(Ihandle* ih)
{
  iupeflSetPosSize(ih, ih->x, ih->y, ih->currentwidth, ih->currentheight);
}

static int eflTableSetSortableAttrib(Ihandle* ih, const char* value)
{
  if (iupStrBoolean(value))
    ih->data->sortable = 1;
  else
  {
    IeflTableData* data = IEFL_TABLE_DATA(ih);

    ih->data->sortable = 0;

    if (data)
    {
      data->sort_column = 0;
      eflTableUpdateSortIndicators(ih);
    }
  }

  return 0;
}

static int eflTableSetAllowReorderAttrib(Ihandle* ih, const char* value)
{
  (void)ih;
  (void)value;
  return 1;
}

static int eflTableSetUserResizeAttrib(Ihandle* ih, const char* value)
{
  if (iupStrBoolean(value))
    ih->data->user_resize = 1;
  else
  {
    IeflTableData* data = IEFL_TABLE_DATA(ih);

    ih->data->user_resize = 0;

    if (data && data->header_labels)
    {
      int i;
      for (i = 0; i < ih->data->num_col; i++)
      {
        if (data->header_labels[i])
          efl_ui_widget_cursor_set(data->header_labels[i], NULL);
      }
    }
  }
  return 0;
}

IUP_SDK_API void iupdrvTableInitClass(Iclass* ic)
{
  ic->Map = eflTableMapMethod;
  ic->UnMap = eflTableUnMapMethod;
  ic->LayoutUpdate = eflTableLayoutUpdateMethod;

  iupClassRegisterAttribute(ic, "SIZE", NULL, NULL, NULL, NULL, IUPAF_NO_SAVE | IUPAF_NOT_MAPPED);

  iupClassRegisterReplaceAttribFunc(ic, "SORTABLE", NULL, eflTableSetSortableAttrib);
  iupClassRegisterAttribute(ic, "ALLOWREORDER", NULL, eflTableSetAllowReorderAttrib, IUPAF_SAMEASSYSTEM, "NO", IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "EDITABLE", NULL, NULL, NULL, NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "EDITABLE", NULL, NULL, IUPAF_NO_INHERIT);

  iupClassRegisterReplaceAttribFunc(ic, "USERRESIZE", NULL, eflTableSetUserResizeAttrib);
}
