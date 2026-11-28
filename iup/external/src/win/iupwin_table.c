/** \file
 * \brief Table Control - Windows driver
 *
 * See Copyright Notice in "iup.h"
 */

#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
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
#include "iup_key.h"
#include "iup_table.h"
#include "iup_image.h"
#include "iup_hashtable.h"

#include "iupwin_drv.h"
#include "iupwin_darkmode.h"
#include "iupwin_handle.h"
#include "iupwin_draw.h"
#include "iupwin_str.h"


static COLORREF winTableFocusRectColor(COLORREF bg_color)
{
  unsigned char r = GetRValue(bg_color);
  unsigned char g = GetGValue(bg_color);
  unsigned char b = GetBValue(bg_color);
  int luminance = (r * 299 + g * 587 + b * 114) / 1000;
  if (luminance > 127)
    return RGB(r * 40 / 100, g * 40 / 100, b * 40 / 100);
  else
    return RGB(r + (255 - r) * 60 / 100, g + (255 - g) * 60 / 100, b + (255 - b) * 60 / 100);
}

/****************************************************************************
 * Data Structure
 ****************************************************************************/

#define WIN_TABLE_AUTOSIZE (WM_APP + 1)
#define WIN_TABLE_MULTISEL (WM_APP + 2)
#define WIN_TABLE_AUTOSIZE_ROWS 100

typedef struct _IwinTableData {
  HWND list_view;

  int* col_widths;             /* Width of each column (pixels) */
  BOOL* col_width_set;         /* TRUE if RASTERWIDTH was set or the user resized the column */
  char** col_titles;
  BOOL autosize_pending;
  BOOL multisel_pending;

  /* Cell storage (normal mode) */
  char*** cell_values;         /* [num_lin][num_col] -> string */

  int current_row;             /* Currently focused row (1-based, 0=none) */
  int current_col;             /* Currently focused column (1-based, 0=none) */

  int sort_column;             /* Currently sorted column (1-based, 0=none) */
  char sort_ascending;         /* Sort direction: 1=ascending, -1=descending, 0=not sorted */

  BOOL show_grid;
  HFONT hfont;

  HWND edit_control;
  int edit_row;                /* Row being edited (1-based) */
  int edit_col;                /* Column being edited (1-based) */
  BOOL edit_ending;            /* Flag to prevent WM_KILLFOCUS interference */

  int suppress_callbacks;

  BOOL laid_out;
  int scroll_lin;              /* scroll requested before the first layout */
  int scroll_col;
  int origin_lin;
  int origin_col;

  /* Column reorder drag state */
  int drag_source_col;
  int drag_target_col;
  BOOL is_dragging;
  int drag_start_x;
  int drag_start_y;

  /* Row reorder drag state */
  int drag_source_row;
  BOOL row_dragging;
} IwinTableData;

#define IWIN_TABLE_DATA(ih) ((IwinTableData*)((ih)->data->native_data))

/****************************************************************************
 * Utilities
 ****************************************************************************/

static HWND winTableGetListView(Ihandle* ih)
{
  IwinTableData* data = IWIN_TABLE_DATA(ih);
  return data ? data->list_view : NULL;
}

static void winTableFreeCell(char** cell)
{
  if (cell && *cell)
  {
    free(*cell);
    *cell = NULL;
  }
}

static void winTableSetCell(char** cell, const char* value)
{
  if (*cell)
    free(*cell);

  if (value && value[0])
    *cell = iupStrDup(value);
  else
    *cell = NULL;
}

static UINT winTableGetColAlignment(Ihandle* ih, int col)
{
  char name[50];
  char* align;

  snprintf(name, sizeof(name), "ALIGNMENT%d", col);
  align = iupAttribGet(ih, name);
  if (!align)
    return DT_LEFT;

  if (iupStrEqualNoCase(align, "ARIGHT") || iupStrEqualNoCase(align, "RIGHT"))
    return DT_RIGHT;
  if (iupStrEqualNoCase(align, "ACENTER") || iupStrEqualNoCase(align, "CENTER"))
    return DT_CENTER;

  return DT_LEFT;
}

static void winTableQueueAutoSize(Ihandle* ih)
{
  IwinTableData* data = IWIN_TABLE_DATA(ih);

  if (data && data->list_view && !data->autosize_pending)
  {
    data->autosize_pending = TRUE;
    PostMessage(data->list_view, WIN_TABLE_AUTOSIZE, 0, 0);
  }
}

static void winTableQueueAutoSizeFrom(Ihandle* ih, int lin)
{
  if (lin <= WIN_TABLE_AUTOSIZE_ROWS)
    winTableQueueAutoSize(ih);
}

static void winTableAutoSizeColumns(Ihandle* ih)
{
  IwinTableData* data = IWIN_TABLE_DATA(ih);
  HWND list_view = winTableGetListView(ih);

  if (!data || !list_view)
    return;

  int num_col = ih->data->num_col;
  int max_rows_to_check = (ih->data->num_lin > WIN_TABLE_AUTOSIZE_ROWS) ? WIN_TABLE_AUTOSIZE_ROWS : ih->data->num_lin;
  int charheight = 0;
  int image_extra = 0;

  if (ih->data->show_image)
  {
    iupdrvFontGetCharSize(ih, NULL, &charheight);
    image_extra = charheight + 4;
  }

  HDC hdc = GetDC(list_view);
  HFONT hFont = (HFONT)SendMessage(list_view, WM_GETFONT, 0, 0);
  HFONT hOldFont = (HFONT)SelectObject(hdc, hFont);

  for (int i = 0; i < num_col; i++)
  {
    if (data->col_width_set[i])
      continue;

    int iup_col = i + 1;
    int max_width = 0;

    if (data->col_titles[i])
    {
      SIZE size;
      if (GetTextExtentPoint32A(hdc, data->col_titles[i], (int)strlen(data->col_titles[i]), &size))
        max_width = size.cx + 20;
    }

    for (int lin = 1; lin <= max_rows_to_check; lin++)
    {
      int cell_width = 0;
      char* value = iupdrvTableGetCellValue(ih, lin, iup_col);
      if (value && *value)
      {
        SIZE size;
        if (GetTextExtentPoint32A(hdc, value, (int)strlen(value), &size))
          cell_width = size.cx;
      }
      cell_width += 16;

      if (ih->data->show_image)
      {
        char* image_name = iupAttribGetId2(ih, "_IUPWIN_CELLIMAGE", lin, iup_col);
        if (!image_name)
          image_name = iupTableGetCellImageCb(ih, lin, iup_col);
        if (image_name)
        {
          HBITMAP hBitmap = ih->data->fit_image ? NULL : (HBITMAP)iupImageGetImage(image_name, ih, 0, NULL);
          if (hBitmap)
          {
            int bmp_w, bmp_h, bpp;
            iupdrvImageGetInfo(hBitmap, &bmp_w, &bmp_h, &bpp);
            cell_width += bmp_w + 6;
          }
          else
            cell_width += image_extra;
        }
      }

      if (cell_width > max_width)
        max_width = cell_width;
    }

    if (max_width < 50)
      max_width = 50;

    data->col_widths[i] = max_width;
    if (!(ih->data->stretch_last && i == num_col - 1) && ListView_GetColumnWidth(list_view, iup_col) != max_width)
      ListView_SetColumnWidth(list_view, iup_col, max_width);
  }

  SelectObject(hdc, hOldFont);
  ReleaseDC(list_view, hdc);
}

static void winTableAdjustColumnWidths(Ihandle* ih)
{
  IwinTableData* data = IWIN_TABLE_DATA(ih);
  HWND list_view = winTableGetListView(ih);

  if (!data || !list_view)
    return;

  int num_col = ih->data->num_col;
  if (num_col <= 0)
    return;

  int last_col_idx = num_col - 1;
  int stretch_last = ih->data->stretch_last && !data->col_width_set[last_col_idx];

  for (int i = 0; i < num_col; i++)
  {
    if (data->col_width_set[i])
      ListView_SetColumnWidth(list_view, i + 1, data->col_widths[i]);
    else if (!(stretch_last && i == last_col_idx))
      data->col_widths[i] = ListView_GetColumnWidth(list_view, i + 1);
  }

  if (stretch_last)
  {
    /* Recompute from the preserved natural width each layout, so it shrinks on restore, not only grows. */
    RECT rect;
    GetClientRect(list_view, &rect);
    int list_width = rect.right - rect.left;

    int used_width = 0;
    for (int i = 0; i < last_col_idx; i++)
      used_width += data->col_widths[i];

    int natural = data->col_widths[last_col_idx];
    int remaining = list_width - used_width;
    int last_width = (remaining > natural) ? remaining : natural;

    if (ListView_GetColumnWidth(list_view, num_col) != last_width)
      ListView_SetColumnWidth(list_view, num_col, last_width);
  }
}

/****************************************************************************
 * Sorting
 ****************************************************************************/

static void winTableUpdateSortArrow(Ihandle* ih, int col)
{
  IwinTableData* data = IWIN_TABLE_DATA(ih);
  HWND list_view = winTableGetListView(ih);

  if (!data || !list_view || col < 1 || col > ih->data->num_col)
    return;

  HWND header = ListView_GetHeader(list_view);
  if (!header)
    return;

  for (int i = 1; i <= ih->data->num_col; i++)
  {
    HDITEM hdi;
    ZeroMemory(&hdi, sizeof(HDITEM));
    hdi.mask = HDI_FORMAT;

    if (Header_GetItem(header, i, &hdi))
    {
      hdi.fmt &= ~(HDF_SORTUP | HDF_SORTDOWN);

      if (i == col)
      {
        if (data->sort_ascending == 1)
          hdi.fmt |= HDF_SORTUP;
        else if (data->sort_ascending == -1)
          hdi.fmt |= HDF_SORTDOWN;
      }

      Header_SetItem(header, i, &hdi);
    }
  }
}

static void winTableSortRows(Ihandle* ih, int col, int ascending)
{
  IwinTableData* data = IWIN_TABLE_DATA(ih);
  HWND list_view = winTableGetListView(ih);
  int num_rows = ih->data->num_lin;
  int num_cols = ih->data->num_col;
  int* order;
  int* new_pos;
  char** images;
  char* selected;

  if (!data->cell_values || num_rows < 2 || col < 1 || col > num_cols)
    return;

  order = (int*)malloc(num_rows * sizeof(int));
  new_pos = (int*)malloc((num_rows + 1) * sizeof(int));
  images = (char**)malloc(num_rows * sizeof(char*));
  selected = (char*)malloc(num_rows);

  for (int i = 0; i < num_rows; i++)
    order[i] = i + 1;

  for (int i = 0; i < num_rows - 1; i++)
  {
    for (int j = 0; j < num_rows - i - 1; j++)
    {
      const char* val1 = data->cell_values[j][col - 1];
      const char* val2 = data->cell_values[j + 1][col - 1];
      int should_swap = 0;

      if (!val1) val1 = "";
      if (!val2) val2 = "";

      int cmp = iupStrCompare(val1, val2, 0, 1);

      if (ascending)
        should_swap = (cmp > 0);  /* Ascending: swap if val1 > val2 */
      else
        should_swap = (cmp < 0);  /* Descending: swap if val1 < val2 */

      if (should_swap)
      {
        char** temp_row = data->cell_values[j];
        int temp_order = order[j];
        data->cell_values[j] = data->cell_values[j + 1];
        data->cell_values[j + 1] = temp_row;
        order[j] = order[j + 1];
        order[j + 1] = temp_order;
      }
    }
  }

  for (int i = 0; i < num_rows; i++)
  {
    new_pos[order[i]] = i + 1;
    selected[i] = (ListView_GetItemState(list_view, i, LVIS_SELECTED) & LVIS_SELECTED) ? 1 : 0;
  }

  for (int c = 1; c <= num_cols; c++)
  {
    for (int i = 0; i < num_rows; i++)
      images[i] = iupStrDup(iupAttribGetId2(ih, "_IUPWIN_CELLIMAGE", i + 1, c));
    for (int i = 0; i < num_rows; i++)
      iupAttribSetStrId2(ih, "_IUPWIN_CELLIMAGE", i + 1, c, images[order[i] - 1]);
    for (int i = 0; i < num_rows; i++)
    {
      if (images[i])
        free(images[i]);
    }
  }

  if (data->current_row > 0 && data->current_row <= num_rows)
    data->current_row = new_pos[data->current_row];

  iupAttribSet(ih, "_IUPTABLE_IGNORE_SELECTION_CB", "1");
  for (int i = 0; i < num_rows; i++)
    ListView_SetItemState(list_view, i, selected[order[i] - 1] ? LVIS_SELECTED : 0, LVIS_SELECTED);
  if (data->current_row > 0)
    ListView_SetItemState(list_view, data->current_row - 1, LVIS_FOCUSED, LVIS_FOCUSED);
  iupAttribSet(ih, "_IUPTABLE_IGNORE_SELECTION_CB", NULL);

  iupTableSortLinAttribs(ih, order);

  free(order);
  free(new_pos);
  free(images);
  free(selected);
}

static void winTableSort(Ihandle* ih, int col)
{
  IwinTableData* data = IWIN_TABLE_DATA(ih);
  HWND list_view = winTableGetListView(ih);

  if (!data || !list_view || col < 1 || col > ih->data->num_col)
    return;

  int ascending = (data->sort_column == col && data->sort_ascending == 1) ? -1 : 1;

  IFni sort_cb = (IFni)IupGetCallback(ih, "SORT_CB");
  if (sort_cb && sort_cb(ih, col) == IUP_IGNORE)
    return;

  data->sort_column = col;
  data->sort_ascending = ascending;

  winTableUpdateSortArrow(ih, col);

  if (iupAttribGetBoolean(ih, "VIRTUALMODE"))
    return;

  winTableSortRows(ih, col, (data->sort_ascending == 1));

  for (int i = 0; i < ih->data->num_lin; i++)
  {
    for (int j = 0; j < ih->data->num_col; j++)
    {
      const char* value = data->cell_values[i][j];
      LVITEM item;
      ZeroMemory(&item, sizeof(LVITEM));
      item.mask = LVIF_TEXT;
      item.iItem = i;
      item.iSubItem = j + 1;  /* Skip dummy column at index 0 */
      item.pszText = iupwinStrToSystem(value ? value : "");
      ListView_SetItem(list_view, &item);
    }
  }

  InvalidateRect(list_view, NULL, TRUE);
}

/****************************************************************************
 * Column Reorder
 ****************************************************************************/

static void winTableMoveColumn(Ihandle* ih, int from_col, int to_col, int attribs)
{
  IwinTableData* data = IWIN_TABLE_DATA(ih);
  if (!data || from_col == to_col)
    return;

  int from = from_col - 1;
  int to = to_col - 1;
  int num_lin = ih->data->num_lin;
  int i;

  HWND list_view = winTableGetListView(ih);
  int last = ih->data->num_col - 1;
  int stretch_last = ih->data->stretch_last && !data->col_width_set[last];
  if (list_view)
  {
    for (i = 0; i < ih->data->num_col; i++)
    {
      if (!(stretch_last && i == last))
        data->col_widths[i] = ListView_GetColumnWidth(list_view, i + 1);
    }
  }

  int tw = data->col_widths[from];
  BOOL ts = data->col_width_set[from];
  char* tt = data->col_titles[from];
  int step = (from < to) ? 1 : -1;

  for (i = from; i != to; i += step)
  {
    data->col_widths[i] = data->col_widths[i + step];
    data->col_width_set[i] = data->col_width_set[i + step];
    data->col_titles[i] = data->col_titles[i + step];
  }
  data->col_widths[to] = tw;
  data->col_width_set[to] = ts;
  data->col_titles[to] = tt;

  if (data->cell_values)
  {
    for (int lin = 0; lin < num_lin; lin++)
    {
      char** row = data->cell_values[lin];
      if (!row)
        continue;

      char* tv = row[from];
      for (i = from; i != to; i += step)
        row[i] = row[i + step];
      row[to] = tv;
    }
  }

  for (int lin = 1; lin <= num_lin; lin++)
  {
    char* image = iupAttribGetId2(ih, "_IUPWIN_CELLIMAGE", lin, from_col);
    char* saved = image ? iupStrDup(image) : NULL;
    for (i = from_col; i != to_col; i += step)
      iupAttribSetStrId2(ih, "_IUPWIN_CELLIMAGE", lin, i, iupAttribGetId2(ih, "_IUPWIN_CELLIMAGE", lin, i + step));
    iupAttribSetStrId2(ih, "_IUPWIN_CELLIMAGE", lin, to_col, saved);
    if (saved)
      free(saved);
  }

  if (attribs)
    iupTableMoveColAttribs(ih, from_col, to_col);

  if (data->sort_column > 0)
    data->sort_column = iupTableMoveColPos(data->sort_column, from_col, to_col);
  if (data->current_col > 0)
    data->current_col = iupTableMoveColPos(data->current_col, from_col, to_col);
}

static void winTableRefreshAfterReorder(Ihandle* ih)
{
  IwinTableData* data = IWIN_TABLE_DATA(ih);
  HWND list_view = winTableGetListView(ih);
  if (!data || !list_view)
    return;

  for (int i = 0; i < ih->data->num_col; i++)
  {
    LVCOLUMN lvc;
    ZeroMemory(&lvc, sizeof(LVCOLUMN));
    lvc.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT;
    lvc.pszText = iupwinStrToSystem(data->col_titles[i] ? data->col_titles[i] : "");
    lvc.cx = data->col_widths[i];

    char name[50];
    snprintf(name, sizeof(name), "ALIGNMENT%d", i + 1);
    char* align_str = iupAttribGet(ih, name);
    if (align_str)
    {
      if (iupStrEqualNoCase(align_str, "ARIGHT") || iupStrEqualNoCase(align_str, "RIGHT"))
        lvc.fmt = LVCFMT_RIGHT;
      else if (iupStrEqualNoCase(align_str, "ACENTER") || iupStrEqualNoCase(align_str, "CENTER"))
        lvc.fmt = LVCFMT_CENTER;
      else
        lvc.fmt = LVCFMT_LEFT;
    }
    else
      lvc.fmt = LVCFMT_LEFT;

    ListView_SetColumn(list_view, i + 1, &lvc);
  }

  if (data->sort_column > 0)
    winTableUpdateSortArrow(ih, data->sort_column);

  char* virtualmode = iupAttribGet(ih, "VIRTUALMODE");
  if (!iupStrBoolean(virtualmode) && data->cell_values)
  {
    for (int r = 0; r < ih->data->num_lin; r++)
    {
      for (int c = 0; c < ih->data->num_col; c++)
      {
        LVITEM item;
        ZeroMemory(&item, sizeof(LVITEM));
        item.mask = LVIF_TEXT;
        item.iItem = r;
        item.iSubItem = c + 1;
        item.pszText = iupwinStrToSystem(data->cell_values[r][c] ? data->cell_values[r][c] : "");
        ListView_SetItem(list_view, &item);
      }
    }
  }

  InvalidateRect(list_view, NULL, TRUE);
}

static void winTableMoveRow(Ihandle* ih, int from0, int to0)
{
  IwinTableData* data = IWIN_TABLE_DATA(ih);
  HWND list_view = winTableGetListView(ih);
  int num_lin = ih->data->num_lin;
  int num_col = ih->data->num_col;
  char** row;
  int l, c;

  if (!data || !list_view || !data->cell_values)
    return;
  if (from0 == to0 || from0 < 0 || to0 < 0 || from0 >= num_lin || to0 >= num_lin)
    return;

  row = data->cell_values[from0];
  if (from0 < to0)
    for (l = from0; l < to0; l++)
      data->cell_values[l] = data->cell_values[l + 1];
  else
    for (l = from0; l > to0; l--)
      data->cell_values[l] = data->cell_values[l - 1];
  data->cell_values[to0] = row;

  iupTableMoveLinAttribs(ih, from0 + 1, to0 + 1);

  for (c = 1; c <= num_col; c++)
  {
    char* img = iupAttribGetId2(ih, "_IUPWIN_CELLIMAGE", from0 + 1, c);
    char* saved = img ? iupStrDup(img) : NULL;
    if (from0 < to0)
      for (l = from0 + 1; l < to0 + 1; l++)
        iupAttribSetStrId2(ih, "_IUPWIN_CELLIMAGE", l, c, iupAttribGetId2(ih, "_IUPWIN_CELLIMAGE", l + 1, c));
    else
      for (l = from0 + 1; l > to0 + 1; l--)
        iupAttribSetStrId2(ih, "_IUPWIN_CELLIMAGE", l, c, iupAttribGetId2(ih, "_IUPWIN_CELLIMAGE", l - 1, c));
    iupAttribSetStrId2(ih, "_IUPWIN_CELLIMAGE", to0 + 1, c, saved);
    if (saved) free(saved);
  }

  {
    int lo = (from0 < to0) ? from0 : to0;
    int hi = (from0 < to0) ? to0 : from0;
    for (l = lo; l <= hi; l++)
      for (c = 0; c < num_col; c++)
      {
        LVITEM item;
        ZeroMemory(&item, sizeof(LVITEM));
        item.mask = LVIF_TEXT;
        item.iItem = l;
        item.iSubItem = c + 1;
        item.pszText = iupwinStrToSystem(data->cell_values[l][c] ? data->cell_values[l][c] : "");
        ListView_SetItem(list_view, &item);
      }
    InvalidateRect(list_view, NULL, TRUE);
  }

  ListView_SetItemState(list_view, -1, 0, LVIS_SELECTED | LVIS_FOCUSED);
  ListView_SetItemState(list_view, to0, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
  data->current_row = to0 + 1;
}

static int winTableFindTargetColumn(Ihandle* ih, HWND header, int x)
{
  int num_col = ih->data->num_col;

  for (int i = 1; i <= num_col; i++)
  {
    RECT rc;
    Header_GetItemRect(header, i, &rc);
    int mid_x = (rc.left + rc.right) / 2;
    if (x < mid_x)
      return i;
  }

  return num_col;
}

static LRESULT CALLBACK winTableHeaderWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR uIdSubclass, DWORD_PTR dwRefData)
{
  Ihandle* ih = (Ihandle*)dwRefData;
  IwinTableData* data = IWIN_TABLE_DATA(ih);

  if (!data)
    return DefSubclassProc(hwnd, msg, wp, lp);

  switch (msg)
  {
    case WM_LBUTTONDOWN:
    {
      if (!ih->data->allow_reorder)
        break;

      int x = GET_X_LPARAM(lp);
      int y = GET_Y_LPARAM(lp);

      HDHITTESTINFO ht;
      ht.pt.x = x;
      ht.pt.y = y;
      int hit = (int)SendMessage(hwnd, HDM_HITTEST, 0, (LPARAM)&ht);

      if (hit >= 0 && ht.iItem > 0)
      {
        if (ih->data->user_resize && (ht.flags & (HHT_ONDIVIDER | HHT_ONDIVOPEN)))
          break;
        data->drag_source_col = ht.iItem;
        data->drag_target_col = ht.iItem;
        data->drag_start_x = x;
        data->drag_start_y = y;
        data->is_dragging = FALSE;
        SetCapture(hwnd);
        return 0;
      }
      break;
    }

    case WM_MOUSEMOVE:
    {
      if (data->drag_source_col == 0)
        break;

      int x = GET_X_LPARAM(lp);
      int y = GET_Y_LPARAM(lp);

      if (!data->is_dragging)
      {
        int dx = x - data->drag_start_x;
        int dy = y - data->drag_start_y;
        if (dx * dx + dy * dy < 25)
          return 0;
        data->is_dragging = TRUE;
      }

      int target = winTableFindTargetColumn(ih, hwnd, x);
      if (target >= 1 && target != data->drag_target_col)
      {
        data->drag_target_col = target;
        InvalidateRect(hwnd, NULL, FALSE);
      }
      return 0;
    }

    case WM_LBUTTONUP:
    {
      if (data->drag_source_col == 0)
        break;

      ReleaseCapture();

      int source = data->drag_source_col;
      int target = data->drag_target_col;
      BOOL was_dragging = data->is_dragging;

      data->drag_source_col = 0;
      data->drag_target_col = 0;
      data->is_dragging = FALSE;

      InvalidateRect(hwnd, NULL, TRUE);

      if (was_dragging && source != target && source >= 1 && target >= 1)
      {
        IFnii cb = (IFnii)IupGetCallback(ih, "REORDER_CB");
        if (!cb || cb(ih, source, target) != IUP_IGNORE)
        {
          winTableMoveColumn(ih, source, target, 1);
          winTableRefreshAfterReorder(ih);
          winTableAdjustColumnWidths(ih);
        }
      }
      else if (!was_dragging && source >= 1)
      {
        if (ih->data->sortable)
          winTableSort(ih, source);
      }
      return 0;
    }

    case WM_PAINT:
    {
      if (data->is_dragging && data->drag_source_col != data->drag_target_col)
      {
        LRESULT lr = DefSubclassProc(hwnd, msg, wp, lp);

        int target = data->drag_target_col;
        int source = data->drag_source_col;
        RECT rc;
        Header_GetItemRect(hwnd, target, &rc);

        HDC hdc = GetDC(hwnd);
        HPEN pen = CreatePen(PS_SOLID, 2, RGB(0, 120, 215));
        HPEN old_pen = (HPEN)SelectObject(hdc, pen);

        int indicator_x = (source < target) ? rc.right : rc.left;

        MoveToEx(hdc, indicator_x, rc.top, NULL);
        LineTo(hdc, indicator_x, rc.bottom);

        SelectObject(hdc, old_pen);
        DeleteObject(pen);
        ReleaseDC(hwnd, hdc);

        return lr;
      }
      break;
    }

    case WM_NCDESTROY:
      RemoveWindowSubclass(hwnd, winTableHeaderWndProc, uIdSubclass);
      break;
  }

  return DefSubclassProc(hwnd, msg, wp, lp);
}

/****************************************************************************
 * Cell Operations
 ****************************************************************************/

IUP_SDK_API void iupdrvTableSetCellValue(Ihandle* ih, int lin, int col, const char* value)
{
  IwinTableData* data = IWIN_TABLE_DATA(ih);
  HWND list_view = winTableGetListView(ih);

  if (!data || !list_view)
    return;

  if (lin < 1 || lin > ih->data->num_lin || col < 1 || col > ih->data->num_col)
    return;

  char* virtualmode = iupAttribGet(ih, "VIRTUALMODE");
  if (!iupStrBoolean(virtualmode))
  {
    winTableSetCell(&data->cell_values[lin-1][col-1], value);
  }

  LVITEM item;
  ZeroMemory(&item, sizeof(LVITEM));
  item.mask = LVIF_TEXT;
  item.iItem = lin - 1;  /* Convert to 0-based */
  item.iSubItem = col;  /* Dummy column at 0, real columns at 1..num_col */
  item.pszText = iupwinStrToSystem(value ? value : "");
  ListView_SetItem(list_view, &item);
  winTableQueueAutoSizeFrom(ih, lin);
}

IUP_SDK_API char* iupdrvTableGetCellValue(Ihandle* ih, int lin, int col)
{
  IwinTableData* data = IWIN_TABLE_DATA(ih);
  HWND list_view = winTableGetListView(ih);

  if (!data || !list_view)
    return NULL;

  if (lin < 1 || lin > ih->data->num_lin || col < 1 || col > ih->data->num_col)
    return NULL;

  char* virtualmode = iupAttribGet(ih, "VIRTUALMODE");
  if (iupStrBoolean(virtualmode))
  {
    sIFnii value_cb = (sIFnii)IupGetCallback(ih, "VALUE_CB");
    if (value_cb)
      return value_cb(ih, lin, col);
    return NULL;
  }
  else
  {
    return data->cell_values[lin-1][col-1];
  }
}

static void winTableGrowRowHeight(HWND list_view, int height)
{
  HIMAGELIST list = ListView_GetImageList(list_view, LVSIL_SMALL);
  RECT item;
  int cx, cy;

  if (list && ImageList_GetIconSize(list, &cx, &cy) && cy >= height)
    return;
  if (!list && ListView_GetItemCount(list_view) > 0 && ListView_GetItemRect(list_view, 0, &item, LVIR_BOUNDS) && item.bottom - item.top >= height)
    return;

  list = ListView_SetImageList(list_view, ImageList_Create(1, height, ILC_COLOR, 1, 0), LVSIL_SMALL);
  if (list)
    ImageList_Destroy(list);
  InvalidateRect(list_view, NULL, FALSE);
}

static void winTableFitRowToImage(Ihandle* ih, HWND list_view, HBITMAP hBitmap)
{
  int bmp_w, bmp_h, bpp;

  if (ih->data->fit_image || !list_view || !hBitmap || !ListView_GetImageList(list_view, LVSIL_SMALL))
    return;

  iupdrvImageGetInfo(hBitmap, &bmp_w, &bmp_h, &bpp);
  winTableGrowRowHeight(list_view, bmp_h + 4);
}

static void winTableFitRowToFont(Ihandle* ih, HWND list_view, const char* font)
{
  HFONT hFont, hOldFont;
  TEXTMETRIC tm;
  HDC hdc;

  if (!list_view || !font || !font[0])
    return;

  hFont = iupwinGetHFont(ih, font);
  if (!hFont)
    return;

  hdc = GetDC(list_view);
  hOldFont = (HFONT)SelectObject(hdc, hFont);
  GetTextMetrics(hdc, &tm);
  SelectObject(hdc, hOldFont);
  ReleaseDC(list_view, hdc);

  winTableGrowRowHeight(list_view, tm.tmHeight + 4);
}

static void winTableFitRowToFonts(Ihandle* ih, HWND list_view)
{
  char* name = iupTableFirst(ih->attrib);
  while (name)
  {
    if (iupStrEqualPartial(name, "FONT") && name[4] >= '0' && name[4] <= '9')
      winTableFitRowToFont(ih, list_view, (const char*)iupTableGetCurr(ih->attrib));
    name = iupTableNext(ih->attrib);
  }
}

IUP_SDK_API void iupdrvTableSetCellImage(Ihandle* ih, int lin, int col, const char* image)
{
  if (!ih->handle)
    return;

  if (lin < 1 || lin > ih->data->num_lin || col < 1 || col > ih->data->num_col)
    return;

  iupAttribSetStrId2(ih, "_IUPWIN_CELLIMAGE", lin, col, image);

  HWND list_view = winTableGetListView(ih);
  if (image)
    winTableFitRowToImage(ih, list_view, (HBITMAP)iupImageGetImage(image, ih, 0, NULL));
  if (list_view)
    InvalidateRect(list_view, NULL, FALSE);
  winTableQueueAutoSizeFrom(ih, lin);
}

/****************************************************************************
 * Column Operations
 ****************************************************************************/

IUP_SDK_API void iupdrvTableSetColTitle(Ihandle* ih, int col, const char* title)
{
  IwinTableData* data = IWIN_TABLE_DATA(ih);
  HWND list_view = winTableGetListView(ih);

  if (!data || !list_view)
    return;

  if (col < 1 || col > ih->data->num_col)
    return;

  if (data->col_titles[col-1])
    free(data->col_titles[col-1]);
  data->col_titles[col-1] = title ? iupStrDup(title) : NULL;

  LVCOLUMN lvc;
  ZeroMemory(&lvc, sizeof(LVCOLUMN));
  lvc.mask = LVCF_TEXT | LVCF_FMT;
  lvc.pszText = iupwinStrToSystem(title ? title : "");

  {
    char name[50];
    snprintf(name, sizeof(name), "ALIGNMENT%d", col);
    char* align_str = iupAttribGet(ih, name);

    if (align_str)
    {
      if (iupStrEqualNoCase(align_str, "ARIGHT") || iupStrEqualNoCase(align_str, "RIGHT"))
        lvc.fmt = LVCFMT_RIGHT;
      else if (iupStrEqualNoCase(align_str, "ACENTER") || iupStrEqualNoCase(align_str, "CENTER"))
        lvc.fmt = LVCFMT_CENTER;
      else
        lvc.fmt = LVCFMT_LEFT;
    }
    else
    {
      lvc.fmt = LVCFMT_LEFT;
    }
  }

  ListView_SetColumn(list_view, col, &lvc);
  winTableQueueAutoSize(ih);
}

IUP_SDK_API char* iupdrvTableGetColTitle(Ihandle* ih, int col)
{
  IwinTableData* data = IWIN_TABLE_DATA(ih);

  if (!data)
    return NULL;

  if (col < 1 || col > ih->data->num_col)
    return NULL;

  return data->col_titles[col-1];
}

IUP_SDK_API void iupdrvTableSetSortSign(Ihandle* ih, int col, int sign)
{
  IwinTableData* data = IWIN_TABLE_DATA(ih);

  if (!data || col < 1 || col > ih->data->num_col)
    return;

  data->sort_column = sign ? col : 0;
  data->sort_ascending = (char)sign;

  winTableUpdateSortArrow(ih, col);
}

IUP_SDK_API int iupdrvTableGetSortSign(Ihandle* ih, int col)
{
  IwinTableData* data = IWIN_TABLE_DATA(ih);

  if (!data || data->sort_column != col)
    return 0;

  return data->sort_ascending;
}

IUP_SDK_API void iupdrvTableSetColWidth(Ihandle* ih, int col, int width)
{
  IwinTableData* data = IWIN_TABLE_DATA(ih);
  HWND list_view = winTableGetListView(ih);

  if (!data || !list_view)
    return;

  if (col < 1 || col > ih->data->num_col)
    return;

  data->col_widths[col-1] = width;
  data->col_width_set[col-1] = TRUE;

  ListView_SetColumnWidth(list_view, col, width);

  winTableAdjustColumnWidths(ih);
}

IUP_SDK_API int iupdrvTableGetColWidth(Ihandle* ih, int col)
{
  IwinTableData* data = IWIN_TABLE_DATA(ih);
  HWND list_view = winTableGetListView(ih);

  if (!data || !list_view)
    return 0;

  if (col < 1 || col > ih->data->num_col)
    return 0;

  return ListView_GetColumnWidth(list_view, col);
}

/****************************************************************************
 * Selection
 ****************************************************************************/

static void winTableInvalidateCell(HWND list_view, int lin, int col)
{
  if (lin <= 0 || col <= 0)
    return;

  RECT rc;
  ListView_GetSubItemRect(list_view, lin - 1, col, LVIR_BOUNDS, &rc);
  InvalidateRect(list_view, &rc, FALSE);
}

IUP_SDK_API void iupdrvTableSetFocusCell(Ihandle* ih, int lin, int col)
{
  IwinTableData* data = IWIN_TABLE_DATA(ih);
  HWND list_view = winTableGetListView(ih);

  if (!data || !list_view)
    return;

  if (lin < 0 || col < 0)
    return;

  if (lin > ih->data->num_lin || col > ih->data->num_col)
    return;

  winTableInvalidateCell(list_view, data->current_row, data->current_col);

  data->current_row = lin;
  data->current_col = col;

  if (lin == 0 || col == 0)
  {
    ListView_SetItemState(list_view, -1, 0, LVIS_SELECTED | LVIS_FOCUSED);
    return;
  }

  data->suppress_callbacks = 1;

  if (iupStrEqualNoCase(iupAttribGetStr(ih, "SELECTIONMODE"), "NONE") || iupTableCellsMode(ih))
  {
    ListView_SetItemState(list_view, lin - 1, LVIS_FOCUSED, LVIS_FOCUSED);
  }
  else
  {
    ListView_SetItemState(list_view, -1, 0, LVIS_SELECTED);
    ListView_SetItemState(list_view, lin - 1, LVIS_FOCUSED | LVIS_SELECTED, LVIS_FOCUSED | LVIS_SELECTED);
  }

  iupdrvTableScrollToCell(ih, lin, col);

  winTableInvalidateCell(list_view, lin, col);

  data->suppress_callbacks = 0;
}

IUP_SDK_API void iupdrvTableGetFocusCell(Ihandle* ih, int* lin, int* col)
{
  IwinTableData* data = IWIN_TABLE_DATA(ih);
  HWND list_view = winTableGetListView(ih);

  if (!data || !list_view)
  {
    *lin = 0;
    *col = 0;
    return;
  }

  *lin = data->current_row;
  *col = data->current_col;
}

/****************************************************************************
 * Scrolling
 ****************************************************************************/

IUP_SDK_API int iupdrvTableIsLinSelected(Ihandle* ih, int lin)
{
  HWND list_view = winTableGetListView(ih);

  if (!list_view || lin < 1 || lin > ih->data->num_lin)
    return 0;

  return (ListView_GetItemState(list_view, lin - 1, LVIS_SELECTED) & LVIS_SELECTED) ? 1 : 0;
}

IUP_SDK_API void iupdrvTableSelectLin(Ihandle* ih, int lin, int select)
{
  HWND list_view = winTableGetListView(ih);

  if (!list_view || lin < 1 || lin > ih->data->num_lin)
    return;

  ListView_SetItemState(list_view, lin - 1, select ? LVIS_SELECTED : 0, LVIS_SELECTED);
}

IUP_SDK_API int* iupdrvTableGetSelectedLins(Ihandle* ih, int* count)
{
  HWND list_view = winTableGetListView(ih);
  int* lins;
  int total, item, i = 0;

  *count = 0;

  if (!list_view)
    return NULL;

  total = ListView_GetSelectedCount(list_view);
  if (total <= 0)
    return NULL;

  lins = (int*)malloc(sizeof(int) * total);

  item = ListView_GetNextItem(list_view, -1, LVNI_SELECTED);
  while (item >= 0 && i < total)
  {
    lins[i++] = item + 1;
    item = ListView_GetNextItem(list_view, item, LVNI_SELECTED);
  }

  *count = i;
  return lins;
}

IUP_SDK_API void iupdrvTableScrollToCell(Ihandle* ih, int lin, int col)
{
  HWND list_view = winTableGetListView(ih);

  if (!list_view)
    return;

  if (lin < 1 || lin > ih->data->num_lin)
    return;

  {
    IwinTableData* data = IWIN_TABLE_DATA(ih);
    if (data && !data->laid_out)
    {
      data->scroll_lin = lin;
      data->scroll_col = col;
      if (iupAttribGet(ih, "_IUPTABLE_IGNORE_SCROLL"))
        iupAttribSet(ih, "_IUPTABLE_SCROLL_PENDING", "1");
      return;
    }
  }

  ListView_EnsureVisible(list_view, lin - 1, FALSE);

  if (col >= 1 && col <= ih->data->num_col)
  {
    RECT client, cell;
    GetClientRect(list_view, &client);
    if (ListView_GetSubItemRect(list_view, lin - 1, col, LVIR_BOUNDS, &cell))
    {
      if (cell.left < client.left)
        ListView_Scroll(list_view, cell.left - client.left, 0);
      else if (cell.right > client.right)
        ListView_Scroll(list_view, (cell.right - client.right < cell.left - client.left) ? cell.right - client.right : cell.left - client.left, 0);
    }
  }
}

IUP_SDK_API void iupdrvTableGetOrigin(Ihandle* ih, int* lin, int* col)
{
  HWND list_view = winTableGetListView(ih);
  int top, c;

  *lin = 0;
  *col = 0;
  if (!list_view || ih->data->num_lin < 1 || ih->data->num_col < 1)
    return;

  top = ListView_GetTopIndex(list_view);
  if (top < 0)
    top = 0;
  if (top >= ih->data->num_lin)
    top = ih->data->num_lin - 1;
  *lin = top + 1;

  *col = 1;
  for (c = 1; c <= ih->data->num_col; c++)
  {
    RECT cell;
    if (ListView_GetSubItemRect(list_view, top, c, LVIR_BOUNDS, &cell) && cell.right > 0)
    {
      *col = c;
      break;
    }
  }
}

static void winTableApplyOrigin(Ihandle* ih, HWND list_view, int lin, int col)
{
  RECT cell;
  int top = ListView_GetTopIndex(list_view);

  if (lin > 0 && lin <= ih->data->num_lin && ListView_GetItemRect(list_view, top, &cell, LVIR_BOUNDS))
    ListView_Scroll(list_view, 0, (lin - 1 - top) * (cell.bottom - cell.top));

  if (col > 0 && col <= ih->data->num_col && ih->data->num_lin > 0)
  {
    top = ListView_GetTopIndex(list_view);
    if (ListView_GetSubItemRect(list_view, top, col, LVIR_BOUNDS, &cell) && cell.left != 0)
      ListView_Scroll(list_view, cell.left, 0);
  }
}

IUP_SDK_API void iupdrvTableSetOrigin(Ihandle* ih, int lin, int col)
{
  HWND list_view = winTableGetListView(ih);
  IwinTableData* data = IWIN_TABLE_DATA(ih);

  if (!list_view || !data)
    return;

  if (!data->laid_out)
  {
    if (lin)
      data->origin_lin = lin;
    if (col)
      data->origin_col = col;
    if (iupAttribGet(ih, "_IUPTABLE_IGNORE_SCROLL"))
      iupAttribSet(ih, "_IUPTABLE_SCROLL_PENDING", "1");
    return;
  }

  winTableApplyOrigin(ih, list_view, lin, col);
}

/****************************************************************************
 * Display
 ****************************************************************************/

IUP_SDK_API void iupdrvTableRedraw(Ihandle* ih)
{
  HWND list_view = winTableGetListView(ih);
  if (list_view)
    InvalidateRect(list_view, NULL, FALSE);
  winTableQueueAutoSize(ih);
}

IUP_SDK_API void iupdrvTableUpdateCellStyle(Ihandle* ih, int lin, int col)
{
  HWND list_view = winTableGetListView(ih);
  if (!list_view)
    return;

  winTableFitRowToFont(ih, list_view, iupAttribGetId2(ih, "FONT", lin, col));

  if (lin > 0)
    ListView_RedrawItems(list_view, lin - 1, lin - 1);
  else
    InvalidateRect(list_view, NULL, FALSE);
}

IUP_SDK_API void iupdrvTableSetShowGrid(Ihandle* ih, int show)
{
  IwinTableData* data = IWIN_TABLE_DATA(ih);
  HWND list_view = winTableGetListView(ih);

  if (!data || !list_view)
    return;

  data->show_grid = show ? TRUE : FALSE;

  InvalidateRect(list_view, NULL, TRUE);
}

static int win_table_row_height = -1;
static int win_table_header_height = -1;

static void winTableMeasureRowMetrics(Ihandle* ih)
{
  if (win_table_row_height >= 0)
    return;

  HWND temp_list = CreateWindowEx(
    WS_EX_CLIENTEDGE,
    WC_LISTVIEW,
    NULL,
    WS_CHILD | LVS_REPORT | LVS_SINGLESEL,
    0, 0, 200, 200,
    GetDesktopWindow(),
    NULL,
    NULL,
    NULL
  );

  if (!temp_list)
  {
    int charheight;
    iupdrvFontGetCharSize(ih, NULL, &charheight);
    win_table_row_height = charheight + 4;
    win_table_header_height = charheight + 8;
    return;
  }

  LVCOLUMN col;
  ZeroMemory(&col, sizeof(LVCOLUMN));
  col.mask = LVCF_TEXT | LVCF_WIDTH;
  col.pszText = TEXT("Test");
  col.cx = 100;
  ListView_InsertColumn(temp_list, 0, &col);

  LVITEM item;
  ZeroMemory(&item, sizeof(LVITEM));
  item.mask = LVIF_TEXT;
  item.iItem = 0;
  item.pszText = TEXT("WWWWWWWWWW");
  ListView_InsertItem(temp_list, &item);

  RECT rect;
  if (ListView_GetItemRect(temp_list, 0, &rect, LVIR_BOUNDS))
    win_table_row_height = rect.bottom - rect.top;
  else
  {
    int charheight;
    iupdrvFontGetCharSize(ih, NULL, &charheight);
    win_table_row_height = charheight + 4;
  }

  HWND header = ListView_GetHeader(temp_list);
  if (header)
  {
    RECT header_rect;
    GetWindowRect(header, &header_rect);
    win_table_header_height = header_rect.bottom - header_rect.top;
  }
  else
  {
    win_table_header_height = win_table_row_height + 4;
  }

  DestroyWindow(temp_list);
}

IUP_SDK_API int iupdrvTableGetRowHeight(Ihandle* ih)
{
  IwinTableData* data = IWIN_TABLE_DATA(ih);
  HWND list_view = winTableGetListView(ih);
  (void)data;

  if (list_view && ih->data->num_lin > 0)
  {
    RECT rect;
    if (ListView_GetItemRect(list_view, 0, &rect, LVIR_BOUNDS))
    {
      int height = rect.bottom - rect.top;
      if (height > 0)
        return height;
    }
  }

  winTableMeasureRowMetrics(ih);
  return win_table_row_height;
}

IUP_SDK_API int iupdrvTableGetHeaderHeight(Ihandle* ih)
{
  HWND list_view = winTableGetListView(ih);

  if (list_view)
  {
    HWND header = ListView_GetHeader(list_view);
    if (header)
    {
      RECT rect;
      GetWindowRect(header, &rect);
      int height = rect.bottom - rect.top;
      if (height > 0)
        return height;
    }
  }

  winTableMeasureRowMetrics(ih);
  return win_table_header_height;
}

IUP_SDK_API void iupdrvTableAddBorders(Ihandle* ih, int* w, int* h)
{
  int sb_size = iupdrvGetScrollbarSize();

  int border = GetSystemMetrics(SM_CXEDGE) * 2;

  *w += sb_size + border;

  *h += border;

  int visiblecolumns = iupAttribGetInt(ih, "VISIBLECOLUMNS");
  if (visiblecolumns > 0 && ih->data->num_col > visiblecolumns)
    *h += sb_size;
}

/****************************************************************************
 * Table Structure
 ****************************************************************************/

static int winTableFollowPos(int cur, int pos, int delta, int count)
{
  if (cur <= 0)
    return cur;
  if (cur >= pos && !(delta < 0 && cur == pos))
    cur += delta;
  if (cur > count)
    cur = count;
  return cur;
}

static void winTableFollowLins(Ihandle* ih, HWND list_view, int* selected, int sel_count, int pos, int delta)
{
  IwinTableData* data = IWIN_TABLE_DATA(ih);
  int i;

  if (selected)
  {
    ListView_SetItemState(list_view, -1, 0, LVIS_SELECTED);
    for (i = 0; i < sel_count; i++)
    {
      int lin = selected[i];
      if (delta < 0 && lin == pos)
        continue;
      if (lin >= pos)
        lin += delta;
      if (lin <= ih->data->num_lin)
        ListView_SetItemState(list_view, lin - 1, LVIS_SELECTED, LVIS_SELECTED);
    }
    free(selected);
  }

  data->current_row = winTableFollowPos(data->current_row, pos, delta, ih->data->num_lin);
  winTableInvalidateCell(list_view, data->current_row, data->current_col);
}

IUP_SDK_API void iupdrvTableSetNumLin(Ihandle* ih, int num_lin)
{
  IwinTableData* data = IWIN_TABLE_DATA(ih);
  HWND list_view = winTableGetListView(ih);

  if (!data || !list_view)
    return;

  int old_num_lin = ih->data->num_lin;

  if (num_lin == old_num_lin)
    return;

  char* virtualmode = iupAttribGet(ih, "VIRTUALMODE");
  int sel_count = 0;
  int* selected = iupStrBoolean(virtualmode) ? iupdrvTableGetSelectedLins(ih, &sel_count) : NULL;
  if (iupStrBoolean(virtualmode))
  {
    ListView_SetItemCountEx(list_view, num_lin, LVSICF_NOINVALIDATEALL | LVSICF_NOSCROLL);
  }
  else
  {
    if (num_lin < old_num_lin)
    {
      for (int i = num_lin; i < old_num_lin; i++)
        ListView_DeleteItem(list_view, num_lin);
    }
    else
    {
      for (int i = old_num_lin; i < num_lin; i++)
      {
        LVITEM item;
        ZeroMemory(&item, sizeof(LVITEM));
        item.mask = LVIF_TEXT;
        item.iItem = i;
        item.pszText = iupwinStrToSystem("");
        ListView_InsertItem(list_view, &item);
      }
    }
  }

  if (!iupStrBoolean(virtualmode))
  {
    char*** new_cell_values = (char***)calloc(num_lin, sizeof(char**));

    for (int i = 0; i < num_lin; i++)
    {
      new_cell_values[i] = (char**)calloc(ih->data->num_col, sizeof(char*));

      if (i < old_num_lin)
      {
        for (int j = 0; j < ih->data->num_col; j++)
          new_cell_values[i][j] = data->cell_values[i][j];
      }
    }

    for (int i = num_lin; i < old_num_lin; i++)
    {
      for (int j = 0; j < ih->data->num_col; j++)
        winTableFreeCell(&data->cell_values[i][j]);
      free(data->cell_values[i]);
    }

    if (data->cell_values)
      free(data->cell_values);

    data->cell_values = new_cell_values;
  }

  ih->data->num_lin = num_lin;
  winTableFollowLins(ih, list_view, selected, sel_count, num_lin + 1, 0);

  winTableQueueAutoSizeFrom(ih, (num_lin < old_num_lin ? num_lin : old_num_lin) + 1);
}

IUP_SDK_API void iupdrvTableSetNumCol(Ihandle* ih, int num_col)
{
  IwinTableData* data = IWIN_TABLE_DATA(ih);
  HWND list_view = winTableGetListView(ih);

  if (!data || !list_view)
    return;

  int old_num_col = ih->data->num_col;

  if (num_col == old_num_col)
    return;

  if (num_col < old_num_col)
  {
    for (int i = num_col; i < old_num_col; i++)
      ListView_DeleteColumn(list_view, num_col + 1);
  }
  else
  {
    for (int i = old_num_col; i < num_col; i++)
    {
      LVCOLUMN lvc;
      ZeroMemory(&lvc, sizeof(LVCOLUMN));
      lvc.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT;
      lvc.pszText = iupwinStrToSystem("");
      lvc.cx = 100;
      lvc.fmt = LVCFMT_LEFT;
      ListView_InsertColumn(list_view, i + 1, &lvc);
    }
  }

  int* new_col_widths = (int*)calloc(num_col, sizeof(int));
  BOOL* new_col_width_set = (BOOL*)calloc(num_col, sizeof(BOOL));
  char** new_col_titles = (char**)calloc(num_col, sizeof(char*));

  for (int i = 0; i < num_col; i++)
  {
    if (i < old_num_col)
    {
      new_col_widths[i] = data->col_widths[i];
      new_col_width_set[i] = data->col_width_set[i];
      new_col_titles[i] = data->col_titles[i];
    }
    else
    {
      new_col_widths[i] = 100;
      new_col_width_set[i] = FALSE;
      new_col_titles[i] = NULL;
    }
  }

  for (int i = num_col; i < old_num_col; i++)
  {
    if (data->col_titles[i])
      free(data->col_titles[i]);
  }

  if (data->col_widths)
    free(data->col_widths);
  if (data->col_width_set)
    free(data->col_width_set);
  if (data->col_titles)
    free(data->col_titles);

  data->col_widths = new_col_widths;
  data->col_width_set = new_col_width_set;
  data->col_titles = new_col_titles;

  char* virtualmode = iupAttribGet(ih, "VIRTUALMODE");
  if (!iupStrBoolean(virtualmode))
  {
    for (int i = 0; i < ih->data->num_lin; i++)
    {
      char** new_row = (char**)calloc(num_col, sizeof(char*));

      for (int j = 0; j < num_col; j++)
      {
        if (j < old_num_col)
          new_row[j] = data->cell_values[i][j];
        else
          new_row[j] = NULL;
      }

      for (int j = num_col; j < old_num_col; j++)
        winTableFreeCell(&data->cell_values[i][j]);

      if (data->cell_values[i])
        free(data->cell_values[i]);

      data->cell_values[i] = new_row;
    }
  }

  ih->data->num_col = num_col;
  if (data->sort_column > num_col)
    data->sort_column = 0;
  if (data->current_col > num_col)
    data->current_col = num_col;
  winTableQueueAutoSize(ih);
}

IUP_SDK_API void iupdrvTableAddLin(Ihandle* ih, int pos)
{
  IwinTableData* data = IWIN_TABLE_DATA(ih);
  HWND list_view = winTableGetListView(ih);

  if (!data || !list_view)
    return;

  if (pos < 1 || pos > ih->data->num_lin + 1)
    pos = ih->data->num_lin + 1;
  pos--;

  char* virtualmode = iupAttribGet(ih, "VIRTUALMODE");
  int sel_count = 0;
  int* selected = iupStrBoolean(virtualmode) ? iupdrvTableGetSelectedLins(ih, &sel_count) : NULL;
  if (iupStrBoolean(virtualmode))
  {
    ListView_SetItemCountEx(list_view, ih->data->num_lin + 1, LVSICF_NOINVALIDATEALL | LVSICF_NOSCROLL);
  }
  else
  {
    LVITEM item;
    ZeroMemory(&item, sizeof(LVITEM));
    item.mask = LVIF_TEXT;
    item.iItem = pos;
    item.pszText = iupwinStrToSystem("");
    ListView_InsertItem(list_view, &item);

    int new_num_lin = ih->data->num_lin + 1;
    char*** new_cell_values = (char***)calloc(new_num_lin, sizeof(char**));

    for (int i = 0; i < new_num_lin; i++)
    {
      new_cell_values[i] = (char**)calloc(ih->data->num_col, sizeof(char*));

      if (i < pos)
      {
        for (int j = 0; j < ih->data->num_col; j++)
          new_cell_values[i][j] = data->cell_values[i][j];
      }
      else if (i > pos)
      {
        for (int j = 0; j < ih->data->num_col; j++)
          new_cell_values[i][j] = data->cell_values[i - 1][j];
      }
    }

    /* Free old row pointers (but not cell contents, they were moved) */
    for (int i = 0; i < ih->data->num_lin; i++)
      free(data->cell_values[i]);

    if (data->cell_values)
      free(data->cell_values);

    data->cell_values = new_cell_values;
  }

  ih->data->num_lin++;
  winTableFollowLins(ih, list_view, selected, sel_count, pos + 1, 1);
  winTableQueueAutoSizeFrom(ih, pos);
}

IUP_SDK_API void iupdrvTableDelLin(Ihandle* ih, int pos)
{
  IwinTableData* data = IWIN_TABLE_DATA(ih);
  HWND list_view = winTableGetListView(ih);

  if (!data || !list_view)
    return;

  if (pos < 1 || pos > ih->data->num_lin)
    return;

  char* virtualmode = iupAttribGet(ih, "VIRTUALMODE");
  int sel_count = 0;
  int* selected = iupStrBoolean(virtualmode) ? iupdrvTableGetSelectedLins(ih, &sel_count) : NULL;
  if (iupStrBoolean(virtualmode))
  {
    ListView_SetItemCountEx(list_view, ih->data->num_lin - 1, LVSICF_NOINVALIDATEALL | LVSICF_NOSCROLL);
  }
  else
  {
    ListView_DeleteItem(list_view, pos - 1);

    for (int j = 0; j < ih->data->num_col; j++)
      winTableFreeCell(&data->cell_values[pos - 1][j]);

    int new_num_lin = ih->data->num_lin - 1;
    char*** new_cell_values = (char***)calloc(new_num_lin, sizeof(char**));

    for (int i = 0; i < new_num_lin; i++)
    {
      new_cell_values[i] = (char**)calloc(ih->data->num_col, sizeof(char*));

      if (i < pos - 1)
      {
        for (int j = 0; j < ih->data->num_col; j++)
          new_cell_values[i][j] = data->cell_values[i][j];
      }
      else
      {
        for (int j = 0; j < ih->data->num_col; j++)
          new_cell_values[i][j] = data->cell_values[i + 1][j];
      }
    }

    /* Free old row pointers (but not cell contents, they were moved) */
    for (int i = 0; i < ih->data->num_lin; i++)
      free(data->cell_values[i]);

    if (data->cell_values)
      free(data->cell_values);

    data->cell_values = new_cell_values;
  }

  ih->data->num_lin--;
  winTableFollowLins(ih, list_view, selected, sel_count, pos, -1);
  winTableQueueAutoSizeFrom(ih, pos);
}

IUP_SDK_API void iupdrvTableAddCol(Ihandle* ih, int pos)
{
  HWND list_view = winTableGetListView(ih);

  if (!list_view)
    return;

  IwinTableData* data = IWIN_TABLE_DATA(ih);
  int focus_col = data ? data->current_col : 0;

  iupdrvTableSetNumCol(ih, ih->data->num_col + 1);
  if (pos < ih->data->num_col)
    winTableMoveColumn(ih, ih->data->num_col, pos, 0);
  if (data)
    data->current_col = winTableFollowPos(focus_col, pos, 1, ih->data->num_col);
  winTableRefreshAfterReorder(ih);
}

IUP_SDK_API void iupdrvTableDelCol(Ihandle* ih, int pos)
{
  HWND list_view = winTableGetListView(ih);

  if (!list_view)
    return;

  if (pos < 1 || pos > ih->data->num_col)
    return;

  IwinTableData* data = IWIN_TABLE_DATA(ih);
  int focus_col = data ? data->current_col : 0;

  if (pos < ih->data->num_col)
    winTableMoveColumn(ih, pos, ih->data->num_col, 0);
  iupdrvTableSetNumCol(ih, ih->data->num_col - 1);
  if (data)
    data->current_col = winTableFollowPos(focus_col, pos, -1, ih->data->num_col);
  winTableRefreshAfterReorder(ih);
}

/****************************************************************************
 * Attribute Handlers
 ****************************************************************************/

static int winTableSetSortableAttrib(Ihandle* ih, const char* value)
{
  IwinTableData* data = IWIN_TABLE_DATA(ih);
  HWND list_view = winTableGetListView(ih);

  if (iupStrBoolean(value))
    ih->data->sortable = 1;
  else
  {
    ih->data->sortable = 0;

    if (data && list_view)
    {
      data->sort_column = 0;
      data->sort_ascending = 0;

      HWND header = ListView_GetHeader(list_view);
      if (header)
      {
        for (int i = 0; i < ih->data->num_col; i++)
        {
          HDITEM hdi;
          ZeroMemory(&hdi, sizeof(HDITEM));
          hdi.mask = HDI_FORMAT;

          if (Header_GetItem(header, i, &hdi))
          {
            hdi.fmt &= ~(HDF_SORTUP | HDF_SORTDOWN);
            Header_SetItem(header, i, &hdi);
          }
        }
      }
    }
  }

  return 0;
}

static int winTableSetAllowReorderAttrib(Ihandle* ih, const char* value)
{
  if (iupStrBoolean(value))
    ih->data->allow_reorder = 1;
  else
    ih->data->allow_reorder = 0;

  return 0;
}

static int winTableSetUserResizeAttrib(Ihandle* ih, const char* value)
{
  HWND list_view = winTableGetListView(ih);

  if (iupStrBoolean(value))
    ih->data->user_resize = 1;
  else
    ih->data->user_resize = 0;

  if (list_view)
  {
    HWND header = ListView_GetHeader(list_view);
    if (header)
    {
      DWORD style = GetWindowLong(header, GWL_STYLE);

      if (ih->data->user_resize)
      {
        style &= ~HDS_NOSIZING;
      }
      else
      {
        style |= HDS_NOSIZING;
      }

      SetWindowLong(header, GWL_STYLE, style);
    }
  }

  return 0;
}

static int winTableSetAlignmentAttrib(Ihandle* ih, int col, const char* value)
{
  HWND list_view = winTableGetListView(ih);

  if (!list_view || col < 1 || col > ih->data->num_col)
    return 0;

  LVCOLUMN lvc;
  ZeroMemory(&lvc, sizeof(LVCOLUMN));
  lvc.mask = LVCF_FMT;

  if (!ListView_GetColumn(list_view, col, &lvc))
    return 0;

  lvc.fmt &= ~(LVCFMT_LEFT | LVCFMT_RIGHT | LVCFMT_CENTER);

  if (iupStrEqualNoCase(value, "ARIGHT") || iupStrEqualNoCase(value, "RIGHT"))
    lvc.fmt |= LVCFMT_RIGHT;
  else if (iupStrEqualNoCase(value, "ACENTER") || iupStrEqualNoCase(value, "CENTER"))
    lvc.fmt |= LVCFMT_CENTER;
  else
    lvc.fmt |= LVCFMT_LEFT;

  ListView_SetColumn(list_view, col, &lvc);
  InvalidateRect(list_view, NULL, TRUE);

  return 1;
}

/****************************************************************************
 * Callbacks
 ****************************************************************************/

static int winTableCallEnterItemCB(Ihandle* ih, int lin, int col)
{
  IFnii cb = (IFnii)IupGetCallback(ih, "ENTERITEM_CB");
  if (cb)
    return cb(ih, lin, col);
  return IUP_DEFAULT;
}

static void winTableFlushMultiSelection(Ihandle* ih)
{
  IwinTableData* data = IWIN_TABLE_DATA(ih);
  if (data && data->multisel_pending)
  {
    data->multisel_pending = FALSE;
    iupTableCallMultiSelectionCb(ih);
  }
}

static int winTableCallClickCB(Ihandle* ih, int lin, int col, char* status)
{
  IFniis cb = (IFniis)IupGetCallback(ih, "CLICK_CB");
  if (cb)
    return cb(ih, lin, col, status);
  return IUP_DEFAULT;
}

static void winTableStartEdit(Ihandle* ih, int lin, int col);

static COLORREF winTableDefaultColor(const char* global, int sys_index)
{
  unsigned char r, g, b;
  if (iupStrToRGB(IupGetGlobal(global), &r, &g, &b))
    return RGB(r, g, b);
  return GetSysColor(sys_index);
}

/* Recolor the header text from its NM_CUSTOMDRAW (reflected to the list view); chain the default
   proc first so the list view's own drawing is intact. */
static int winTableCtrlMsgProc(Ihandle* ih, UINT msg, WPARAM wp, LPARAM lp, LRESULT* result)
{
  if (msg == WM_THEMECHANGED)  /* re-apply base colors on a light/dark switch */
  {
    IwinTableData* data = IWIN_TABLE_DATA(ih);
    if (data && data->list_view)
    {
      ListView_SetBkColor(data->list_view, winTableDefaultColor("TXTBGCOLOR", COLOR_WINDOW));
      ListView_SetTextBkColor(data->list_view, winTableDefaultColor("TXTBGCOLOR", COLOR_WINDOW));
      ListView_SetTextColor(data->list_view, winTableDefaultColor("TXTFGCOLOR", COLOR_WINDOWTEXT));
    }
  }

  if (msg == WM_NOTIFY && iupwinDarkModeEnabled())
  {
    NMHDR* nmhdr = (NMHDR*)lp;
    IwinTableData* data = IWIN_TABLE_DATA(ih);
    if (nmhdr && nmhdr->code == NM_CUSTOMDRAW && data &&
        nmhdr->hwndFrom == (HWND)SendMessage(data->list_view, LVM_GETHEADER, 0, 0))
    {
      LPNMCUSTOMDRAW nmcd = (LPNMCUSTOMDRAW)lp;
      WNDPROC oldProc = (WNDPROC)IupGetCallback(ih, "_IUPWIN_OLDWNDPROC_CB");

      CallWindowProc(oldProc, ih->handle, msg, wp, lp);

      if (nmcd->dwDrawStage == CDDS_PREPAINT)
        *result = CDRF_NOTIFYITEMDRAW;
      else
      {
        if (nmcd->dwDrawStage == CDDS_ITEMPREPAINT)
          SetTextColor(nmcd->hdc, winTableDefaultColor("TXTFGCOLOR", COLOR_WINDOWTEXT));
        *result = CDRF_DODEFAULT;
      }
      return 1;
    }
  }
  return iupwinBaseMsgProc(ih, msg, wp, lp, result);
}

static int winTableNotifyCallback(Ihandle* ih, void* msg_info, int* result)
{
  IwinTableData* data = IWIN_TABLE_DATA(ih);
  NMHDR* nmhdr = (NMHDR*)msg_info;

  if (!data)
    return 0;

  switch (nmhdr->code)
  {
    case LVN_BEGINDRAG:
    {
      if (ih->data->show_dragdrop)
      {
        LPNMLISTVIEW pnmv = (LPNMLISTVIEW)msg_info;
        data->drag_source_row = pnmv->iItem;
        data->row_dragging = TRUE;
        SetCapture(data->list_view);
      }
      else if (iupAttribGetBoolean(ih, "DRAGSOURCE"))
      {
        /* the list view detects the drag itself, DragDetect never sees it */
        LPNMLISTVIEW pnmv = (LPNMLISTVIEW)msg_info;
        POINT pt = pnmv->ptAction;
        ClientToScreen(ih->handle, &pt);
        IupSetStrf(ih, "DRAGSTART", "%d,%d", (int)pt.x, (int)pt.y);
      }
      break;
    }

    case LVN_GETDISPINFO:
    {
      NMLVDISPINFO* plvdi = (NMLVDISPINFO*)msg_info;

      if (plvdi->item.mask & LVIF_TEXT)
      {
        if (plvdi->item.iSubItem == 0)
        {
          plvdi->item.pszText[0] = 0;
          break;
        }

        int lin = plvdi->item.iItem + 1;  /* Convert to 1-based */
        int col = plvdi->item.iSubItem;  /* Already matches IUP column (dummy at 0) */

        char* value = iupdrvTableGetCellValue(ih, lin, col);

        if (value && *value)
        {
          TCHAR* tvalue = iupwinStrToSystem(value);
          lstrcpyn(plvdi->item.pszText, tvalue, plvdi->item.cchTextMax);
        }
        else
        {
          plvdi->item.pszText[0] = 0;
        }
      }
      break;
    }

    case LVN_ITEMCHANGING:
    {
      LPNMLISTVIEW pnmv = (LPNMLISTVIEW)msg_info;

      if ((pnmv->uChanged & LVIF_STATE) && (pnmv->uNewState & LVIS_SELECTED) && !(pnmv->uOldState & LVIS_SELECTED) &&
          (iupStrEqualNoCase(iupAttribGetStr(ih, "SELECTIONMODE"), "NONE") || iupTableCellsMode(ih)))
      {
        *result = TRUE;
        return 1;
      }
      break;
    }

    case LVN_ITEMCHANGED:
    {
      LPNMLISTVIEW pnmv = (LPNMLISTVIEW)msg_info;

      if ((pnmv->uChanged & LVIF_STATE) && (pnmv->uNewState & LVIS_SELECTED) &&
          (iupStrEqualNoCase(iupAttribGetStr(ih, "SELECTIONMODE"), "NONE") || iupTableCellsMode(ih)))
      {
        if (pnmv->iItem >= 0 && !iupAttribGet(ih, "_IUPTABLE_IGNORE_SELECTION_CB"))
          data->current_row = pnmv->iItem + 1;
        ListView_SetItemState(data->list_view, pnmv->iItem, 0, LVIS_SELECTED);
        break;
      }

      if ((pnmv->uChanged & LVIF_STATE) && (pnmv->uNewState & LVIS_SELECTED) && !(pnmv->uOldState & LVIS_SELECTED) &&
          !iupAttribGet(ih, "_IUPTABLE_IGNORE_SELECTION_CB"))
      {
        int lin = pnmv->iItem + 1;  /* Convert to 1-based */

        /* Update row (column will be updated in NM_CLICK) */
        data->current_row = lin;
      }

      if ((pnmv->uChanged & LVIF_STATE) && ((pnmv->uNewState ^ pnmv->uOldState) & LVIS_SELECTED) && !data->suppress_callbacks &&
          !iupAttribGet(ih, "_IUPTABLE_IGNORE_SELECTION_CB") && !data->multisel_pending)
      {
        data->multisel_pending = TRUE;
        PostMessage(data->list_view, WIN_TABLE_MULTISEL, 0, 0);
      }

      break;
    }

    case NM_CLICK:
    {
      LPNMITEMACTIVATE pnmia = (LPNMITEMACTIVATE)msg_info;

      if (pnmia->iItem >= 0 && pnmia->iSubItem > 0)  /* Skip dummy column at 0 */
      {
        int lin = pnmia->iItem + 1;  /* Convert to 1-based */
        int col = pnmia->iSubItem;  /* Already matches IUP column (dummy at 0) */

        if (lin != data->current_row || col != data->current_col)
        {
          winTableInvalidateCell(winTableGetListView(ih), data->current_row, data->current_col);

          data->current_row = lin;
          data->current_col = col;

          winTableInvalidateCell(winTableGetListView(ih), lin, col);
        }

        iupTableCellsCollapse(ih);

        winTableFlushMultiSelection(ih);
        if (!data->suppress_callbacks)
          winTableCallEnterItemCB(ih, lin, col);
      }
      break;
    }

    case NM_RCLICK:
    {
      LPNMITEMACTIVATE pnmia = (LPNMITEMACTIVATE)msg_info;

      if (pnmia->iItem >= 0 && pnmia->iSubItem > 0)
      {
        int lin = pnmia->iItem + 1;
        int col = pnmia->iSubItem;

        if (lin != data->current_row || col != data->current_col)
        {
          winTableInvalidateCell(winTableGetListView(ih), data->current_row, data->current_col);

          data->current_row = lin;
          data->current_col = col;

          winTableInvalidateCell(winTableGetListView(ih), lin, col);
        }

        iupAttribSet(ih, "_IUPTABLE_CELLS_KEEP", "1");
        iupTableCellsCollapse(ih);
        iupAttribSet(ih, "_IUPTABLE_CELLS_KEEP", NULL);

        winTableFlushMultiSelection(ih);
        if (!data->suppress_callbacks)
          winTableCallEnterItemCB(ih, lin, col);

        IFnii cb = (IFnii)IupGetCallback(ih, "RIGHTCLICK_CB");
        if (cb)
          cb(ih, lin, col);
      }
      break;
    }

    case NM_DBLCLK:
    {
      LPNMITEMACTIVATE pnmia = (LPNMITEMACTIVATE)msg_info;

      if (pnmia->iItem >= 0)
      {
        int lin = pnmia->iItem + 1;
        int col = (pnmia->iSubItem > 0) ? pnmia->iSubItem : 1;  /* Skip dummy at 0, default to column 1 */

        winTableStartEdit(ih, lin, col);
      }
      break;
    }

    case LVN_COLUMNCLICK:
    {
      if (ih->data->sortable)
      {
        LPNMLISTVIEW pnmv = (LPNMLISTVIEW)msg_info;
        if (pnmv->iSubItem == 0)
          break;  /* Skip dummy column */

        int col = pnmv->iSubItem;  /* Already matches IUP column (dummy at 0) */

        winTableSort(ih, col);
      }
      break;
    }

    case NM_CUSTOMDRAW:
    {
      LPNMLVCUSTOMDRAW lplvcd = (LPNMLVCUSTOMDRAW)msg_info;

      switch (lplvcd->nmcd.dwDrawStage)
      {
        case CDDS_PREPAINT:
          *result = CDRF_NOTIFYITEMDRAW;
          return 1;

        case CDDS_ITEMPREPAINT:
          lplvcd->nmcd.uItemState &= ~CDIS_FOCUS;
          *result = CDRF_NOTIFYSUBITEMDRAW | CDRF_NOTIFYPOSTPAINT;
          return 1;

        case CDDS_ITEMPREPAINT | CDDS_SUBITEM:
        {
          /* Skip dummy column at index 0 */
          if (lplvcd->iSubItem == 0)
          {
            *result = CDRF_DODEFAULT;
            return 1;
          }

          int lin = (int)lplvcd->nmcd.dwItemSpec + 1;  /* Convert to 1-based */
          int col = lplvcd->iSubItem;  /* iSubItem already matches IUP column (dummy at 0) */

          UINT itemState = ListView_GetItemState(data->list_view, lplvcd->nmcd.dwItemSpec, LVIS_SELECTED);
          int is_row_selected = (itemState & LVIS_SELECTED) != 0;
          int cells_selected = iupTableCellsIsSelected(ih, lin, col);

          /* Background color: per-cell > per-column > per-row > alternating */
          char* bgcolor = cells_selected ? iupTableCellsBgColor() : NULL;
          if (!bgcolor)
            bgcolor = iupTableGetCellBgColor(ih, lin, col);

          if (!bgcolor)
            bgcolor = iupTableGetAlternateColor(ih, lin);

          /* Foreground color: per-cell > per-column > per-row */
          char* fgcolor = NULL;
          if (cells_selected)
            fgcolor = iupTableCellsFgColor();
          else if (!is_row_selected)
          {
            fgcolor = iupTableGetCellFgColor(ih, lin, col);
          }

          /* Font: per-cell > per-column > per-row */
          char* font = iupAttribGetId2(ih, "FONT", lin, col);
          if (!font)
            font = iupAttribGetId2(ih, "FONT", 0, col);
          if (!font)
            font = iupAttribGetId2(ih, "FONT", lin, 0);

          HFONT hFont = NULL;
          int font_changed = 0;
          if (font && *font)
          {
            hFont = iupwinGetHFont(ih, font);
            if (hFont)
              font_changed = 1;
          }

          if (ih->data->show_image || is_row_selected)
          {
            HDC hdc = lplvcd->nmcd.hdc;
            RECT rc = lplvcd->nmcd.rc;

            RECT sub_rc;
            sub_rc.top = col;
            sub_rc.left = LVIR_BOUNDS;
            SendMessage(data->list_view, LVM_GETSUBITEMRECT, (WPARAM)lplvcd->nmcd.dwItemSpec, (LPARAM)&sub_rc);
            rc = sub_rc;

            COLORREF bg_color;
            if (is_row_selected)
            {
              bg_color = GetSysColor(COLOR_HIGHLIGHT);
            }
            else if (bgcolor && *bgcolor)
            {
              unsigned char r, g, b;
              if (iupStrToRGB(bgcolor, &r, &g, &b))
                bg_color = RGB(r, g, b);
              else
                bg_color = winTableDefaultColor("TXTBGCOLOR", COLOR_WINDOW);
            }
            else
            {
              bg_color = winTableDefaultColor("TXTBGCOLOR", COLOR_WINDOW);
            }

            SetDCBrushColor(hdc, bg_color);
            FillRect(hdc, &rc, (HBRUSH)GetStockObject(DC_BRUSH));

            COLORREF fg_color;
            if (is_row_selected)
            {
              fg_color = GetSysColor(COLOR_HIGHLIGHTTEXT);
            }
            else if (fgcolor && *fgcolor)
            {
              unsigned char r, g, b;
              if (iupStrToRGB(fgcolor, &r, &g, &b))
                fg_color = RGB(r, g, b);
              else
                fg_color = winTableDefaultColor("TXTFGCOLOR", COLOR_WINDOWTEXT);
            }
            else
            {
              fg_color = winTableDefaultColor("TXTFGCOLOR", COLOR_WINDOWTEXT);
            }

            int img_offset = 0;

            char* image_name = NULL;
            if (ih->data->show_image)
            {
              if (iupStrBoolean(iupAttribGet(ih, "VIRTUALMODE")))
                image_name = iupTableGetCellImageCb(ih, lin, col);
              else
                image_name = iupAttribGetId2(ih, "_IUPWIN_CELLIMAGE", lin, col);
            }

            if (image_name)
            {
              HBITMAP hBitmap = (HBITMAP)iupImageGetImage(image_name, ih, 0, NULL);
              if (hBitmap)
              {
                int bpp, bmp_w, bmp_h;
                int draw_w, draw_h;

                iupdrvImageGetInfo(hBitmap, &bmp_w, &bmp_h, &bpp);
                winTableFitRowToImage(ih, data->list_view, hBitmap);

                draw_w = bmp_w;
                draw_h = bmp_h;

                if (ih->data->fit_image)
                {
                  int available_height = rc.bottom - rc.top - 2;
                  if (bmp_h > available_height && available_height > 0)
                  {
                    draw_w = (bmp_w * available_height) / bmp_h;
                    draw_h = available_height;
                  }
                }

                int img_x = rc.left + 2;
                int img_y = rc.top + (rc.bottom - rc.top - draw_h) / 2;

                iupwinDrawBitmap(hdc, hBitmap, img_x, img_y, draw_w, draw_h, bmp_w, bmp_h, bpp);

                img_offset = draw_w + 4;
              }
            }

            char* value = iupdrvTableGetCellValue(ih, lin, col);
            if (value && *value)
            {
              UINT align = winTableGetColAlignment(ih, col);
              RECT textRc = rc;
              int pad = ih->data->show_image ? 4 : 6;
              UINT ellipsis = ih->data->show_image ? 0 : DT_END_ELLIPSIS;
              textRc.left += img_offset + pad;
              textRc.right -= pad;

              HFONT hDrawFont = hFont;
              if (!hDrawFont)
                hDrawFont = (HFONT)SendMessage(data->list_view, WM_GETFONT, 0, 0);

              HFONT hOldFont = (HFONT)SelectObject(hdc, hDrawFont);

              SetBkMode(hdc, TRANSPARENT);
              SetTextColor(hdc, fg_color);
              DrawText(hdc, iupwinStrToSystem(value), -1, &textRc, align | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | ellipsis);

              SelectObject(hdc, hOldFont);
            }

            if (data->show_grid && lin <= ih->data->num_lin && col <= ih->data->num_col)
            {
              HPEN hPen = CreatePen(PS_SOLID, 1, GetSysColor(COLOR_3DFACE));
              HPEN hOldPen = (HPEN)SelectObject(hdc, hPen);

              MoveToEx(hdc, rc.right - 1, rc.top, NULL);
              LineTo(hdc, rc.right - 1, rc.bottom);

              MoveToEx(hdc, rc.left, rc.bottom - 1, NULL);
              LineTo(hdc, rc.right, rc.bottom - 1);

              SelectObject(hdc, hOldPen);
              DeleteObject(hPen);
            }

            *result = CDRF_SKIPDEFAULT;
            return 1;
          }

          HFONT hOldFont = NULL;
          if (font_changed)
            hOldFont = (HFONT)SelectObject(lplvcd->nmcd.hdc, hFont);

          if (!is_row_selected)
          {
            if (bgcolor && *bgcolor)
            {
              unsigned char r, g, b;
              if (iupStrToRGB(bgcolor, &r, &g, &b))
                lplvcd->clrTextBk = RGB(r, g, b);
              else
                lplvcd->clrTextBk = winTableDefaultColor("TXTBGCOLOR", COLOR_WINDOW);
            }
            else
            {
              lplvcd->clrTextBk = winTableDefaultColor("TXTBGCOLOR", COLOR_WINDOW);
            }

            if (fgcolor && *fgcolor)
            {
              unsigned char r, g, b;
              if (iupStrToRGB(fgcolor, &r, &g, &b))
                lplvcd->clrText = RGB(r, g, b);
              else
                lplvcd->clrText = winTableDefaultColor("TXTFGCOLOR", COLOR_WINDOWTEXT);
            }
            else
            {
              lplvcd->clrText = winTableDefaultColor("TXTFGCOLOR", COLOR_WINDOWTEXT);
            }
          }

          int needs_postpaint = 0;
          if (data->show_grid)
            needs_postpaint = 1;
          else if (font_changed)
            needs_postpaint = 1;

          if (font_changed)
            data->hfont = hOldFont;

          if (needs_postpaint && font_changed)
            *result = CDRF_NOTIFYPOSTPAINT | CDRF_NEWFONT;
          else if (needs_postpaint)
            *result = CDRF_NOTIFYPOSTPAINT;
          else
            *result = CDRF_DODEFAULT;

          return 1;
        }

        case CDDS_ITEMPOSTPAINT | CDDS_SUBITEM:
        {
          /* Skip dummy column at index 0 */
          if (lplvcd->iSubItem == 0)
          {
            *result = CDRF_DODEFAULT;
            return 1;
          }

          int lin = (int)lplvcd->nmcd.dwItemSpec + 1;
          int col = lplvcd->iSubItem;  /* iSubItem already matches IUP column (dummy at 0) */
          HDC hdc = lplvcd->nmcd.hdc;
          RECT rc = lplvcd->nmcd.rc;

          if (data->show_grid && lin <= ih->data->num_lin && col <= ih->data->num_col)
          {
            HPEN hPen = CreatePen(PS_SOLID, 1, GetSysColor(COLOR_3DFACE));
            HPEN hOldPen = (HPEN)SelectObject(hdc, hPen);

            MoveToEx(hdc, rc.right - 1, rc.top, NULL);
            LineTo(hdc, rc.right - 1, rc.bottom);

            MoveToEx(hdc, rc.left, rc.bottom - 1, NULL);
            LineTo(hdc, rc.right, rc.bottom - 1);

            SelectObject(hdc, hOldPen);
            DeleteObject(hPen);
          }

          if (data->hfont)
          {
            SelectObject(hdc, data->hfont);
            data->hfont = NULL;
          }

          *result = CDRF_DODEFAULT;
          return 1;
        }

        case CDDS_ITEMPOSTPAINT:
        {
          if (data->current_row > 0 && data->current_col > 0 &&
              iupAttribGetBoolean(ih, "FOCUSFEEDBACK") &&
              GetFocus() == data->list_view)
          {
            int lin = (int)lplvcd->nmcd.dwItemSpec + 1;
            if (lin == data->current_row)
            {
              RECT rc;
              rc.top = data->current_col;
              rc.left = LVIR_BOUNDS;
              SendMessage(data->list_view, LVM_GETSUBITEMRECT, (WPARAM)lplvcd->nmcd.dwItemSpec, (LPARAM)&rc);

              UINT itemState = ListView_GetItemState(data->list_view, lplvcd->nmcd.dwItemSpec, LVIS_SELECTED);
              COLORREF focus_bg;
              if (itemState & LVIS_SELECTED)
                focus_bg = GetSysColor(COLOR_HIGHLIGHT);
              else
              {
                char* bgcolor = iupTableGetCellBgColor(ih, lin, data->current_col);

                if (bgcolor && *bgcolor)
                {
                  unsigned char r, g, b;
                  if (iupStrToRGB(bgcolor, &r, &g, &b))
                    focus_bg = RGB(r, g, b);
                  else
                    focus_bg = GetSysColor(COLOR_WINDOW);
                }
                else
                  focus_bg = GetSysColor(COLOR_WINDOW);
              }

              HDC hdc = lplvcd->nmcd.hdc;
              HPEN hPen = CreatePen(PS_DOT, 1, winTableFocusRectColor(focus_bg));
              HPEN hOldPen = (HPEN)SelectObject(hdc, hPen);
              HBRUSH hOldBrush = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));

              Rectangle(hdc, rc.left + 1, rc.top + 1, rc.right - 2, rc.bottom - 2);

              SelectObject(hdc, hOldBrush);
              SelectObject(hdc, hOldPen);
              DeleteObject(hPen);
            }
          }

          *result = CDRF_DODEFAULT;
          return 1;
        }
      }
      break;
    }
  }

  return 0;
}

/****************************************************************************
 * Cell Editing
 ****************************************************************************/

static BOOL winTableIsCellEditable(Ihandle* ih, int lin, int col)
{
  if (lin < 1 || col < 1)
    return FALSE;

  char name[50];
  snprintf(name, sizeof(name), "EDITABLE%d", col);
  char* editable = iupAttribGet(ih, name);
  if (!editable)
    editable = iupAttribGet(ih, "EDITABLE");

  return iupStrBoolean(editable);
}

static LRESULT CALLBACK winTableEditWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR uIdSubclass, DWORD_PTR dwRefData);

static void winTableEndEdit(Ihandle* ih, BOOL save)
{
  IwinTableData* data = IWIN_TABLE_DATA(ih);

  if (!data || !data->edit_control)
    return;

  int lin = data->edit_row;
  int col = data->edit_col;

  char buffer[4096];
  GetWindowTextA(data->edit_control, buffer, sizeof(buffer));

  IFniisi editend_cb = (IFniisi)IupGetCallback(ih, "EDITEND_CB");
  if (editend_cb)
  {
    int ret = editend_cb(ih, lin, col, buffer, save ? 1 : 0);
    if (ret == IUP_IGNORE)
      save = FALSE;
  }

  if (save)
  {
    /* Get old value for comparison, must copy before it gets modified */
    char* old_text_ptr = iupdrvTableGetCellValue(ih, lin, col);
    char* old_text = old_text_ptr ? iupStrDup(old_text_ptr) : NULL;

    iupdrvTableSetCellValue(ih, lin, col, buffer);

    int text_changed = 0;
    if (!old_text && *buffer)
      text_changed = 1;
    else if (old_text && strcmp(old_text, buffer) != 0)
      text_changed = 1;

    if (text_changed)
    {
      IFnii value_cb = (IFnii)IupGetCallback(ih, "VALUECHANGED_CB");
      if (value_cb)
        value_cb(ih, lin, col);
    }

    if (old_text)
      free(old_text);
  }

  DestroyWindow(data->edit_control);
  data->edit_control = NULL;
  data->edit_row = 0;
  data->edit_col = 0;
  data->edit_ending = FALSE;

  SetFocus(data->list_view);
}

static LRESULT CALLBACK winTableEditWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR uIdSubclass, DWORD_PTR dwRefData)
{
  Ihandle* ih = (Ihandle*)dwRefData;
  IwinTableData* data = IWIN_TABLE_DATA(ih);

  switch (msg)
  {
    case WM_GETDLGCODE:
      return DLGC_WANTALLKEYS;

    case WM_KEYDOWN:
      if (wp == VK_RETURN || wp == VK_TAB)
      {
        data->edit_ending = TRUE;
        winTableEndEdit(ih, TRUE);
        return 0;
      }
      else if (wp == VK_ESCAPE)
      {
        data->edit_ending = TRUE;
        winTableEndEdit(ih, FALSE);
        return 0;
      }
      break;

    case WM_KILLFOCUS:
      if (!data->edit_ending)
        winTableEndEdit(ih, TRUE);
      return 0;

    case WM_NCDESTROY:
      RemoveWindowSubclass(hwnd, winTableEditWndProc, uIdSubclass);
      break;
  }

  if (msg == WM_CHAR || msg == WM_PASTE || msg == WM_CUT || msg == WM_CLEAR || msg == WM_UNDO ||
      (msg == WM_KEYDOWN && wp == VK_DELETE))
  {
    char before[4096], after[4096];
    DWORD sel_start = 0, sel_end = 0;
    int lin = data->edit_row, col = data->edit_col;
    LRESULT ret;

    GetWindowTextA(hwnd, before, sizeof(before));
    SendMessage(hwnd, EM_GETSEL, (WPARAM)&sel_start, (LPARAM)&sel_end);
    ret = DefSubclassProc(hwnd, msg, wp, lp);
    GetWindowTextA(hwnd, after, sizeof(after));

    if (strcmp(before, after) != 0)
    {
      IFniis cb = (IFniis)IupGetCallback(ih, "EDITCHANGED_CB");
      if (cb && cb(ih, lin, col, after) == IUP_IGNORE)
      {
        SetWindowTextA(hwnd, before);
        SendMessage(hwnd, EM_SETSEL, sel_start, sel_end);
      }
    }
    return ret;
  }

  return DefSubclassProc(hwnd, msg, wp, lp);
}

static void winTableStartEdit(Ihandle* ih, int lin, int col)
{
  IwinTableData* data = IWIN_TABLE_DATA(ih);

  if (!data || !data->list_view)
    return;

  if (!winTableIsCellEditable(ih, lin, col))
    return;

  IFnii editbegin_cb = (IFnii)IupGetCallback(ih, "EDITBEGIN_CB");
  if (editbegin_cb)
  {
    int ret = editbegin_cb(ih, lin, col);
    if (ret == IUP_IGNORE)
      return;
  }

  if (data->edit_control)
    winTableEndEdit(ih, TRUE);

  RECT rect;
  ListView_GetSubItemRect(data->list_view, lin - 1, col, LVIR_LABEL, &rect);

  const char* value = iupdrvTableGetCellValue(ih, lin, col);

  data->edit_control = CreateWindowExA(
    0, "EDIT", value ? value : "",
    WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
    rect.left, rect.top,
    rect.right - rect.left, rect.bottom - rect.top,
    data->list_view, NULL, NULL, NULL);

  if (data->edit_control)
  {
    data->edit_row = lin;
    data->edit_col = col;
    data->edit_ending = FALSE;

    HFONT hFont = (HFONT)SendMessage(data->list_view, WM_GETFONT, 0, 0);
    if (hFont)
      SendMessage(data->edit_control, WM_SETFONT, (WPARAM)hFont, TRUE);

    SetWindowSubclass(data->edit_control, winTableEditWndProc, 0, (DWORD_PTR)ih);

    SetFocus(data->edit_control);
    SendMessage(data->edit_control, EM_SETSEL, 0, -1);
  }
}

/****************************************************************************
 * Keyboard Handling
 ****************************************************************************/

static int winTableKeyProc(Ihandle* ih, HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, LRESULT* result)
{
  IwinTableData* data = IWIN_TABLE_DATA(ih);

  if (!data)
    return 0;

  if (msg == WM_KEYDOWN)
  {
    int lin = data->current_row;
    int col = data->current_col;
    BOOL handled = FALSE;

    if (data->edit_control)
      return 0;

    if ((wp == VK_UP || wp == VK_DOWN) &&
        (GetKeyState(VK_SHIFT) & 0x8000 || GetKeyState(VK_CONTROL) & 0x8000) &&
        iupStrEqualNoCase(iupAttribGetStr(ih, "SELECTIONMODE"), "MULTIPLE"))
      return 0;  /* the list view extends the selection itself */

    if (iupTableCellsMode(ih))
    {
      if (GetKeyState(VK_SHIFT) & 0x8000)
      {
        int dlin = 0, dcol = 0;
        switch (wp)
        {
          case VK_UP:    dlin = -1; break;
          case VK_DOWN:  dlin = 1; break;
          case VK_LEFT:  dcol = -1; break;
          case VK_RIGHT: dcol = 1; break;
        }
        if (dlin || dcol)
        {
          iupTableCellsExtendBy(ih, dlin, dcol);
          return 1;
        }
      }
      else if (wp == 'A' && (GetKeyState(VK_CONTROL) & 0x8000))
      {
        iupTableCellsSelectAll(ih);
        return 1;
      }
    }

    switch (wp)
    {
      case VK_UP:
        if (lin > 1)
        {
          iupdrvTableSetFocusCell(ih, lin - 1, col);
          iupTableCellsCollapse(ih);

          IFnii enteritem_cb = (IFnii)IupGetCallback(ih, "ENTERITEM_CB");
          if (enteritem_cb)
            enteritem_cb(ih, lin - 1, col);

          iupTableCallMultiSelectionCb(ih);
          handled = TRUE;
        }
        break;

      case VK_DOWN:
        if (lin < ih->data->num_lin)
        {
          iupdrvTableSetFocusCell(ih, lin + 1, col);
          iupTableCellsCollapse(ih);

          IFnii enteritem_cb = (IFnii)IupGetCallback(ih, "ENTERITEM_CB");
          if (enteritem_cb)
            enteritem_cb(ih, lin + 1, col);

          iupTableCallMultiSelectionCb(ih);
          handled = TRUE;
        }
        break;


      case VK_LEFT:
        if (col > 1)
        {
          iupdrvTableSetFocusCell(ih, lin, col - 1);
          iupTableCellsCollapse(ih);

          IFnii enteritem_cb = (IFnii)IupGetCallback(ih, "ENTERITEM_CB");
          if (enteritem_cb)
            enteritem_cb(ih, lin, col - 1);

          handled = TRUE;
        }
        break;

      case VK_RIGHT:
        if (col < ih->data->num_col)
        {
          iupdrvTableSetFocusCell(ih, lin, col + 1);
          iupTableCellsCollapse(ih);

          IFnii enteritem_cb = (IFnii)IupGetCallback(ih, "ENTERITEM_CB");
          if (enteritem_cb)
            enteritem_cb(ih, lin, col + 1);

          handled = TRUE;
        }
        break;

      case VK_TAB:
        if (!iupwinKeyEvent(ih, (int)wp, (lp & 0x01000000)? 1: 0, 1))
          handled = TRUE;
        break;

      case VK_RETURN:
      case VK_F2:
        winTableStartEdit(ih, lin, col);
        handled = TRUE;
        break;

      case 'C':
        if (GetKeyState(VK_CONTROL) & 0x8000)
        {
          const char* value = iupdrvTableGetCellValue(ih, lin, col);
          if (value && *value)
          {
            IupSetGlobal("CLIPBOARD", value);
            handled = TRUE;
          }
        }
        break;

      case 'V':
        if (GetKeyState(VK_CONTROL) & 0x8000)
        {
          char name[50];
          snprintf(name, sizeof(name), "EDITABLE%d", col);
          char* editable = iupAttribGet(ih, name);
          if (!editable)
            editable = iupAttribGet(ih, "EDITABLE");

          if (iupStrBoolean(editable))
          {
            const char* text = IupGetGlobal("CLIPBOARD");
            if (text && *text)
            {
              /* Get old value for comparison, must copy before it gets modified */
              char* old_text_ptr = iupdrvTableGetCellValue(ih, lin, col);
              char* old_text = old_text_ptr ? iupStrDup(old_text_ptr) : NULL;

              iupdrvTableSetCellValue(ih, lin, col, text);

              int text_changed = 0;
              if (!old_text && text && *text)
                text_changed = 1;
              else if (old_text && !text)
                text_changed = 1;
              else if (old_text && text && strcmp(old_text, text) != 0)
                text_changed = 1;

              if (text_changed)
              {
                IFnii value_cb = (IFnii)IupGetCallback(ih, "VALUECHANGED_CB");
                if (value_cb)
                  value_cb(ih, lin, col);
              }

              if (old_text)
                free(old_text);

              handled = TRUE;
            }
          }
        }
        break;
    }

    if (handled)
    {
      *result = 0;
      return 1;
    }
  }

  (void)hwnd;
  (void)lp;
  return 0;
}

static LRESULT CALLBACK winTableListViewWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
  LRESULT result = 0;
  WNDPROC oldProc;
  Ihandle* ih;

  ih = iupwinHandleGet(hwnd);
  if (!iupObjectCheck(ih))
    return DefWindowProc(hwnd, msg, wp, lp);

  oldProc = (WNDPROC)IupGetCallback(ih, "_IUPWIN_LISTVIEWOLDPROC_CB");

  if (msg == WM_LBUTTONDOWN || msg == WM_RBUTTONDOWN || msg == WM_MBUTTONDOWN || msg == WM_LBUTTONDBLCLK)
  {
    LVHITTESTINFO ht;
    ZeroMemory(&ht, sizeof(ht));
    ht.pt.x = GET_X_LPARAM(lp);
    ht.pt.y = GET_Y_LPARAM(lp);
    if (ListView_SubItemHitTest(hwnd, &ht) >= 0 && ht.iItem >= 0 && ht.iSubItem > 0)
    {
      char status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;
      int ret;
      iupwinButtonKeySetStatus(LOWORD(wp), status, msg == WM_LBUTTONDBLCLK);
      ret = winTableCallClickCB(ih, ht.iItem + 1, ht.iSubItem, status);
      if (!iupObjectCheck(ih))
        return 0;
      if (ret == IUP_CLOSE)
        IupExitLoop();
      else if (ret == IUP_IGNORE)
        return 0;
    }
  }

  if (msg == WM_SETFOCUS || msg == WM_KILLFOCUS)
  {
    IwinTableData* data = IWIN_TABLE_DATA(ih);
    if (data && data->current_row > 0 && data->current_col > 0)
    {
      winTableInvalidateCell(hwnd, data->current_row, data->current_col);
    }
  }

  if (msg == WM_NOTIFY)
  {
    NMHEADER* nmh = (NMHEADER*)lp;
    IwinTableData* data = IWIN_TABLE_DATA(ih);
    UINT code = nmh->hdr.code;
    int col = (code == HDN_ENDTRACKW || code == HDN_ENDTRACKA || code == HDN_DIVIDERDBLCLICKW || code == HDN_DIVIDERDBLCLICKA) ? nmh->iItem : 0;

    if (data && col >= 1 && col <= ih->data->num_col)
    {
      result = CallWindowProc(oldProc, hwnd, msg, wp, lp);
      data->col_width_set[col - 1] = TRUE;
      if ((code == HDN_ENDTRACKW || code == HDN_ENDTRACKA) && nmh->pitem && (nmh->pitem->mask & HDI_WIDTH))
        data->col_widths[col - 1] = nmh->pitem->cxy;
      else
        data->col_widths[col - 1] = ListView_GetColumnWidth(hwnd, col);
      return result;
    }
  }

  if ((msg == WM_LBUTTONDOWN || msg == WM_MOUSEMOVE) && iupTableCellsMode(ih))
  {
    int shift_press = (msg == WM_LBUTTONDOWN) && (wp & MK_SHIFT);
    int drag = (msg == WM_MOUSEMOVE) && (wp & MK_LBUTTON);

    if (shift_press || drag)
    {
      LVHITTESTINFO ht;
      ZeroMemory(&ht, sizeof(ht));
      ht.pt.x = GET_X_LPARAM(lp);
      ht.pt.y = GET_Y_LPARAM(lp);
      if (ListView_SubItemHitTest(hwnd, &ht) >= 0 && ht.iItem >= 0 && ht.iSubItem > 0)
        iupTableCellsExtendTo(ih, ht.iItem + 1, ht.iSubItem);
      return 0;
    }
  }

  {
    IwinTableData* data = IWIN_TABLE_DATA(ih);
    if (data && data->row_dragging && (msg == WM_MOUSEMOVE || msg == WM_LBUTTONUP))
    {
      POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
      LVINSERTMARK lvim;
      ZeroMemory(&lvim, sizeof(lvim));
      lvim.cbSize = sizeof(lvim);
      ListView_InsertMarkHitTest(hwnd, &pt, &lvim);

      if (msg == WM_MOUSEMOVE)
      {
        ListView_SetInsertMark(hwnd, &lvim);
        return 0;
      }

      ReleaseCapture();
      data->row_dragging = FALSE;

      LVINSERTMARK clear;
      ZeroMemory(&clear, sizeof(clear));
      clear.cbSize = sizeof(clear);
      clear.iItem = -1;
      ListView_SetInsertMark(hwnd, &clear);

      int source = data->drag_source_row;
      data->drag_source_row = -1;
      int drop0 = (lvim.iItem < 0) ? ih->data->num_lin
                                   : lvim.iItem + ((lvim.dwFlags & LVIM_AFTER) ? 1 : 0);

      int is_ctrl = 0;
      if (iupTableCallDragDropCb(ih, source, drop0, &is_ctrl) == IUP_CONTINUE)
      {
        int to0 = (drop0 > source) ? drop0 - 1 : drop0;
        if (to0 >= ih->data->num_lin) to0 = ih->data->num_lin - 1;
        if (to0 < 0) to0 = 0;
        winTableMoveRow(ih, source, to0);
      }
      return 0;
    }
  }

  if (msg == WIN_TABLE_MULTISEL)
  {
    winTableFlushMultiSelection(ih);
    return 0;
  }

  if (msg == WIN_TABLE_AUTOSIZE)
  {
    IwinTableData* data = IWIN_TABLE_DATA(ih);
    if (data)
    {
      RECT rect;
      data->autosize_pending = FALSE;
      GetClientRect(hwnd, &rect);
      if (rect.right - rect.left > 100)
      {
        winTableAutoSizeColumns(ih);
        winTableAdjustColumnWidths(ih);
      }
    }
    return 0;
  }

  if (winTableKeyProc(ih, hwnd, msg, wp, lp, &result))
    return result;

  if (msg == WM_PAINT)
  {
    result = CallWindowProc(oldProc, hwnd, msg, wp, lp);
    if (iupObjectCheck(ih))
      iupTableNotifyScroll(ih);
    return result;
  }

  return CallWindowProc(oldProc, hwnd, msg, wp, lp);
}

/****************************************************************************
 * Widget Lifecycle
 ****************************************************************************/

static int winTableMapMethod(Ihandle* ih)
{
  DWORD dwStyle, dwExStyle;

  if (!ih->parent)
    return IUP_ERROR;

  IwinTableData* data = (IwinTableData*)calloc(1, sizeof(IwinTableData));
  ih->data->native_data = data;

  int num_col = ih->data->num_col;
  int num_lin = ih->data->num_lin;

  data->col_widths = (int*)calloc(num_col, sizeof(int));
  data->col_width_set = (BOOL*)calloc(num_col, sizeof(BOOL));
  data->col_titles = (char**)calloc(num_col, sizeof(char*));

  for (int i = 0; i < num_col; i++)
  {
    data->col_widths[i] = 100;
    data->col_width_set[i] = FALSE;
  }

  char* virtualmode = iupAttribGet(ih, "VIRTUALMODE");
  if (!iupStrBoolean(virtualmode))
  {
    data->cell_values = (char***)calloc(num_lin, sizeof(char**));
    for (int i = 0; i < num_lin; i++)
      data->cell_values[i] = (char**)calloc(num_col, sizeof(char*));
  }

  data->current_row = 0;
  data->current_col = 0;
  data->sort_column = 0;
  data->sort_ascending = 0;
  data->show_grid = iupAttribGetBoolean(ih, "SHOWGRID");
  data->suppress_callbacks = 0;
  data->hfont = NULL;

  /* no WS_VISIBLE initially, shown after the first layout */
  dwStyle = WS_CHILD | WS_BORDER | WS_TABSTOP | LVS_REPORT | LVS_SHOWSELALWAYS;

  if (!iupStrEqualNoCase(iupAttribGetStr(ih, "SELECTIONMODE"), "MULTIPLE"))
    dwStyle |= LVS_SINGLESEL;

  if (iupStrBoolean(virtualmode))
    dwStyle |= LVS_OWNERDATA;

  dwExStyle = 0;

  if (!iupwinCreateWindow(ih, WC_LISTVIEW, dwExStyle, dwStyle, NULL))
    return IUP_ERROR;

  data->list_view = ih->handle;

  ListView_SetBkColor(data->list_view, winTableDefaultColor("TXTBGCOLOR", COLOR_WINDOW));
  ListView_SetTextBkColor(data->list_view, winTableDefaultColor("TXTBGCOLOR", COLOR_WINDOW));
  ListView_SetTextColor(data->list_view, winTableDefaultColor("TXTFGCOLOR", COLOR_WINDOWTEXT));

  /* no LVS_EX_GRIDLINES, the grid is custom drawn */
  DWORD exStyle = LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER;
  ListView_SetExtendedListViewStyle(data->list_view, exStyle);

  if (ih->data->show_image)
  {
    int charheight;
    iupdrvFontGetCharSize(ih, NULL, &charheight);
    int row_h = charheight + 8;
    HIMAGELIST hImgList = ImageList_Create(1, row_h, ILC_COLOR, 1, 0);
    ListView_SetImageList(data->list_view, hImgList, LVSIL_SMALL);
  }

  /* Create dummy column at index 0 to allow alignment of first real column */
  LVCOLUMN lvc_dummy;
  ZeroMemory(&lvc_dummy, sizeof(LVCOLUMN));
  lvc_dummy.mask = LVCF_WIDTH;
  lvc_dummy.cx = 0;
  ListView_InsertColumn(data->list_view, 0, &lvc_dummy);

  winTableFitRowToFonts(ih, data->list_view);

  for (int i = 0; i < num_col; i++)
  {
    LVCOLUMN lvc;
    ZeroMemory(&lvc, sizeof(LVCOLUMN));
    lvc.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT;
    lvc.pszText = iupwinStrToSystem("");
    lvc.cx = data->col_widths[i];

    lvc.fmt = LVCFMT_LEFT;

    ListView_InsertColumn(data->list_view, i + 1, &lvc);
  }

  if (iupStrBoolean(virtualmode))
  {
    ListView_SetItemCountEx(data->list_view, num_lin, LVSICF_NOINVALIDATEALL);
  }
  else
  {
    for (int i = 0; i < num_lin; i++)
    {
      LVITEM item;
      ZeroMemory(&item, sizeof(LVITEM));
      item.mask = LVIF_TEXT;
      item.iItem = i;
      item.pszText = iupwinStrToSystem("");
      ListView_InsertItem(data->list_view, &item);
    }
  }

  IupSetCallback(ih, "_IUPWIN_NOTIFY_CB", (Icallback)winTableNotifyCallback);
  IupSetCallback(ih, "_IUPWIN_CTRLMSGPROC_CB", (Icallback)winTableCtrlMsgProc);

  iupwinHandleAdd(ih, data->list_view);
  IupSetCallback(ih, "_IUPWIN_LISTVIEWOLDPROC_CB", (Icallback)GetWindowLongPtr(data->list_view, GWLP_WNDPROC));
  SetWindowLongPtr(data->list_view, GWLP_WNDPROC, (LONG_PTR)winTableListViewWndProc);

  HWND header = ListView_GetHeader(data->list_view);
  if (header)
  {
    SetWindowSubclass(header, winTableHeaderWndProc, 0, (DWORD_PTR)ih);

    if (!ih->data->user_resize)
    {
      DWORD style = GetWindowLong(header, GWL_STYLE);
      style |= HDS_NOSIZING;
      SetWindowLong(header, GWL_STYLE, style);
    }
  }

  char* focuscell = iupAttribGet(ih, "FOCUSCELL");
  if (focuscell)
  {
    int lin, col;
    if (iupStrToIntInt(focuscell, &lin, &col, ':') == 2)
    {
      iupdrvTableSetFocusCell(ih, lin, col);

      winTableCallEnterItemCB(ih, lin, col);
    }
  }

  iupwinDarkModeApplyToWindow((HWND)SendMessage(data->list_view, LVM_GETHEADER, 0, 0));
  iupwinDarkModeSetNoHover(data->list_view);

  return IUP_NOERROR;
}

static void winTableLayoutUpdateMethod(Ihandle* ih)
{
  IwinTableData* data = IWIN_TABLE_DATA(ih);
  HWND list_view = data ? winTableGetListView(ih) : NULL;
  BOOL was_visible = list_view ? IsWindowVisible(list_view) : FALSE;

  iupdrvBaseLayoutUpdateMethod(ih);

  if (list_view)
  {
    RECT rect;
    GetClientRect(list_view, &rect);
    int width = rect.right - rect.left;

    if (width > 100)
    {
      if (!was_visible)
        winTableAutoSizeColumns(ih);

      winTableAdjustColumnWidths(ih);

      if (!was_visible)
        ShowWindow(list_view, SW_SHOW);

      if (!data->laid_out)
      {
        data->laid_out = TRUE;
        if (data->scroll_lin)
          iupdrvTableScrollToCell(ih, data->scroll_lin, data->scroll_col);
        if (data->origin_lin || data->origin_col)
          winTableApplyOrigin(ih, list_view, data->origin_lin, data->origin_col);
        data->scroll_lin = 0;
        data->origin_lin = 0;
        data->origin_col = 0;
        if (iupAttribGet(ih, "_IUPTABLE_SCROLL_PENDING"))
          iupTableScrollDone(ih);
      }
    }

    /* Repaint after a resize (e.g. maximize/restore); ListView leaves stale rows otherwise. */
    RedrawWindow(list_view, NULL, NULL, RDW_INVALIDATE | RDW_ALLCHILDREN);
  }
}

static void winTableUnMapMethod(Ihandle* ih)
{
  IwinTableData* data = IWIN_TABLE_DATA(ih);

  if (!data)
  {
    iupdrvBaseUnMapMethod(ih);
    return;
  }

  if (data->cell_values)
  {
    for (int i = 0; i < ih->data->num_lin; i++)
    {
      if (data->cell_values[i])
      {
        for (int j = 0; j < ih->data->num_col; j++)
          winTableFreeCell(&data->cell_values[i][j]);
        free(data->cell_values[i]);
      }
    }
    free(data->cell_values);
  }

  if (data->col_titles)
  {
    for (int i = 0; i < ih->data->num_col; i++)
    {
      if (data->col_titles[i])
        free(data->col_titles[i]);
    }
    free(data->col_titles);
  }

  if (data->col_widths)
    free(data->col_widths);

  if (data->col_width_set)
    free(data->col_width_set);

  if (data->edit_control)
  {
    DestroyWindow(data->edit_control);
    data->edit_control = NULL;
  }

  if (data->list_view)
  {
    HIMAGELIST hImgList = ListView_GetImageList(data->list_view, LVSIL_SMALL);
    if (hImgList)
      ImageList_Destroy(hImgList);
  }

  if (data->list_view)
    DestroyWindow(data->list_view);

  free(data);
  ih->data->native_data = NULL;

  iupdrvBaseUnMapMethod(ih);
}

/****************************************************************************
 * Class Initialization
 ****************************************************************************/

IUP_SDK_API void iupdrvTableInitClass(Iclass* ic)
{
  ic->Map = winTableMapMethod;
  ic->UnMap = winTableUnMapMethod;
  ic->LayoutUpdate = winTableLayoutUpdateMethod;

  iupClassRegisterReplaceAttribFunc(ic, "SORTABLE", NULL, winTableSetSortableAttrib);
  iupClassRegisterReplaceAttribFunc(ic, "ALLOWREORDER", NULL, winTableSetAllowReorderAttrib);
  iupClassRegisterReplaceAttribFunc(ic, "USERRESIZE", NULL, winTableSetUserResizeAttrib);

  iupClassRegisterAttribute(ic, "FOCUSFEEDBACK", NULL, NULL, IUPAF_SAMEASSYSTEM, "YES", IUPAF_NO_INHERIT);

  /* the alignment is applied when the titles are set */
  iupClassRegisterAttributeId(ic, "ALIGNMENT", NULL, (IattribSetIdFunc)winTableSetAlignmentAttrib, IUPAF_NO_INHERIT);
}
