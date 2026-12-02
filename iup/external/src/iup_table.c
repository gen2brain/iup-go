/** \file
 * \brief IupTable control core
 *
 * See Copyright Notice in "iup.h"
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "iup.h"
#include "iupcbs.h"

#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_drvfont.h"
#include "iup_drvinfo.h"
#include "iup_stdcontrols.h"
#include "iup_classbase.h"

#include "iup_table.h"


/* ========================================================================= */
/* Validation Functions                                                      */
/* ========================================================================= */

int iupTableCheckCellPos(Ihandle* ih, int lin, int col)
{
  if (lin < 1 || col < 1)
    return 0;
  if (lin > ih->data->num_lin || col > ih->data->num_col)
    return 0;
  return 1;
}

int iupTableMoveColPos(int col, int from_col, int to_col)
{
  if (col == from_col)
    return to_col;
  if (from_col < to_col && col > from_col && col <= to_col)
    return col - 1;
  if (from_col > to_col && col >= to_col && col < from_col)
    return col + 1;
  return col;
}

static void iTableShiftAttribId(Ihandle* ih, const char* name, int from_col, int to_col)
{
  char* value = iupAttribGetId(ih, name, from_col);
  char* saved = value ? iupStrDup(value) : NULL;
  int c;

  if (from_col < to_col)
  {
    for (c = from_col; c < to_col; c++)
      iupAttribSetStrId(ih, name, c, iupAttribGetId(ih, name, c + 1));
  }
  else
  {
    for (c = from_col; c > to_col; c--)
      iupAttribSetStrId(ih, name, c, iupAttribGetId(ih, name, c - 1));
  }

  iupAttribSetStrId(ih, name, to_col, saved);
  if (saved)
    free(saved);
}

static const char* iTableColIdAttribs[6] = { "TITLE", "WIDTH", "RASTERWIDTH", "ALIGNMENT", "EDITABLE", "SORTSIGN" };
static const char* iTableColId2Attribs[5] = { "", "BGCOLOR", "FGCOLOR", "FONT", "IMAGE" };
static const char* iTableLinAttribs[3] = { "BGCOLOR", "FGCOLOR", "FONT" };

typedef struct _ITableRemap
{
  int from, to;
  const int* inv;
  int by_col, clear;
} ITableRemap;

static int iTableParseKey(const char* key, const char** names, int count, int* name_len, int* lin, int* col)
{
  int a;
  for (a = 0; a < count; a++)
  {
    size_t len = strlen(names[a]);
    if (strncmp(key, names[a], len) == 0)
    {
      if (sscanf(key + len, "%d:%d", lin, col) == 2 && *lin >= 0 && *col >= 0)
      {
        char buf[50];
        snprintf(buf, sizeof(buf), "%d:%d", *lin, *col);
        if (strcmp(key + len, buf) == 0)
        {
          *name_len = (int)len;
          return 1;
        }
      }
    }
  }
  return 0;
}

static void iTableRemapAttribs(Ihandle* ih, const char** names, int count, int max_lin, int max_col, const ITableRemap* r)
{
  int total = iupTableCount(ih->attrib);
  char** old_keys;
  char** new_keys;
  char** values;
  char* key;
  int n = 0, i;

  if (total == 0)
    return;

  old_keys = (char**)malloc(total * sizeof(char*));
  new_keys = (char**)malloc(total * sizeof(char*));
  values = (char**)malloc(total * sizeof(char*));

  for (key = iupTableFirst(ih->attrib); key; key = iupTableNext(ih->attrib))
  {
    int name_len, lin, col, pos, new_pos;

    if (!iTableParseKey(key, names, count, &name_len, &lin, &col) || lin > max_lin || col > max_col)
      continue;

    pos = r->by_col ? col : lin;
    if (r->clear)
    {
      if (pos < r->from || pos > r->to)
        continue;
      new_pos = 0;
    }
    else if (r->inv)
    {
      if (pos < 1 || pos > max_lin)
        continue;
      new_pos = r->inv[pos - 1];
    }
    else
      new_pos = iupTableMoveColPos(pos, r->from, r->to);

    if (!r->clear && new_pos == pos)
      continue;

    old_keys[n] = iupStrDup(key);
    if (r->clear)
    {
      new_keys[n] = NULL;
      values[n] = NULL;
    }
    else
    {
      char buf[100];
      snprintf(buf, sizeof(buf), "%.*s%d:%d", name_len, key, r->by_col ? lin : new_pos, r->by_col ? new_pos : col);
      new_keys[n] = iupStrDup(buf);
      values[n] = iupStrDup((char*)iupTableGetCurr(ih->attrib));
    }
    n++;
  }

  for (i = 0; i < n; i++)
    iupAttribSet(ih, old_keys[i], NULL);

  for (i = 0; i < n; i++)
  {
    if (new_keys[i])
      iupAttribSetStr(ih, new_keys[i], values[i]);
    free(old_keys[i]);
    if (new_keys[i])
      free(new_keys[i]);
    if (values[i])
      free(values[i]);
  }

  free(old_keys);
  free(new_keys);
  free(values);
}

void iupTableMoveColAttribs(Ihandle* ih, int from_col, int to_col)
{
  ITableRemap r = { from_col, to_col, NULL, 1, 0 };
  int a;

  if (from_col == to_col)
    return;

  for (a = 0; a < 6; a++)
    iTableShiftAttribId(ih, iTableColIdAttribs[a], from_col, to_col);

  iTableRemapAttribs(ih, iTableColId2Attribs, 5, ih->data->num_lin, from_col > to_col ? from_col : to_col, &r);
}

void iupTableMoveLinAttribs(Ihandle* ih, int from_lin, int to_lin)
{
  ITableRemap r = { from_lin, to_lin, NULL, 0, 0 };

  if (from_lin == to_lin)
    return;

  iTableRemapAttribs(ih, iTableLinAttribs, 3, from_lin > to_lin ? from_lin : to_lin, ih->data->num_col, &r);
}

void iupTableSortLinAttribs(Ihandle* ih, const int* order)
{
  int num_lin = ih->data->num_lin;
  ITableRemap r = { 0, 0, NULL, 0, 0 };
  int* inv;
  int lin;

  if (num_lin < 2)
    return;

  inv = (int*)malloc(num_lin * sizeof(int));
  for (lin = 1; lin <= num_lin; lin++)
    inv[order[lin - 1] - 1] = lin;

  r.inv = inv;
  iTableRemapAttribs(ih, iTableLinAttribs, 3, num_lin, ih->data->num_col, &r);
  free(inv);
}

static void iTableClearLinAttribs(Ihandle* ih, int lin)
{
  int a, col;
  for (a = 0; a < 3; a++)
  {
    for (col = 0; col <= ih->data->num_col; col++)
      iupAttribSetId2(ih, iTableLinAttribs[a], lin, col, NULL);
  }
}

static void iTableClearLinAttribsFrom(Ihandle* ih, int first_lin)
{
  ITableRemap r = { first_lin, ih->data->num_lin, NULL, 0, 1 };

  if (ih->data->num_lin < first_lin)
    return;

  iTableRemapAttribs(ih, iTableLinAttribs, 3, ih->data->num_lin, ih->data->num_col, &r);
}

static void iTableClearColAttribs(Ihandle* ih, int col)
{
  ITableRemap r = { col, col, NULL, 1, 1 };
  int a;

  for (a = 0; a < 6; a++)
    iupAttribSetId(ih, iTableColIdAttribs[a], col, NULL);

  iTableRemapAttribs(ih, iTableColId2Attribs, 5, ih->data->num_lin, col, &r);
}

static int iTableTakeSortSign(Ihandle* ih, int* sign)
{
  int col;
  for (col = 1; col <= ih->data->num_col; col++)
  {
    *sign = iupdrvTableGetSortSign(ih, col);
    if (*sign)
    {
      iupdrvTableSetSortSign(ih, col, 0);
      return col;
    }
  }
  *sign = 0;
  return 0;
}

static void iTableRestoreSortSign(Ihandle* ih, int col, int sign)
{
  if (sign && col >= 1 && col <= ih->data->num_col)
    iupdrvTableSetSortSign(ih, col, sign);
}

/* ========================================================================= */
/* Attribute Get/Set Functions                                              */
/* ========================================================================= */

static char* iTableGetNumLinAttrib(Ihandle* ih)
{
  return iupStrReturnInt(ih->data->num_lin);
}

static int iTableSetNumLinAttrib(Ihandle* ih, const char* value)
{
  int num_lin;
  if (ih->data->in_data_cb)
    return 0;

  if (iupStrToInt(value, &num_lin))
  {
    if (num_lin < 0)
      num_lin = 0;

    if (ih->handle)
    {
      iTableClearLinAttribsFrom(ih, num_lin + 1);
      iupAttribSet(ih, "_IUPTABLE_IGNORE_SELECTION_CB", "1");
      iupdrvTableSetNumLin(ih, num_lin);
      iupAttribSet(ih, "_IUPTABLE_IGNORE_SELECTION_CB", NULL);
    }
    else
      ih->data->num_lin = num_lin;
  }
  return 0;
}

static char* iTableGetNumColAttrib(Ihandle* ih)
{
  return iupStrReturnInt(ih->data->num_col);
}

static int iTableSetNumColAttrib(Ihandle* ih, const char* value)
{
  int num_col;
  if (ih->data->in_data_cb)
    return 0;

  if (iupStrToInt(value, &num_col))
  {
    if (num_col < 0)
      num_col = 0;

    if (ih->handle)
    {
      int col, sign;
      int sort_col = iTableTakeSortSign(ih, &sign);
      for (col = num_col + 1; col <= ih->data->num_col; col++)
        iTableClearColAttribs(ih, col);
      iupAttribSet(ih, "_IUPTABLE_IGNORE_SELECTION_CB", "1");
      iupdrvTableSetNumCol(ih, num_col);
      iupAttribSet(ih, "_IUPTABLE_IGNORE_SELECTION_CB", NULL);
      iTableRestoreSortSign(ih, sort_col, sign);
    }
    else
      ih->data->num_col = num_col;
  }
  return 0;
}

static char* iTableGetCountAttrib(Ihandle* ih)
{
  return iupStrReturnInt(ih->data->num_lin * ih->data->num_col);
}

static int iTableSetAddLinAttrib(Ihandle* ih, const char* value)
{
  int pos = 0;
  if (!ih->handle || ih->data->in_data_cb)
    return 0;

  if (iupStrToInt(value, &pos))
  {
    if (pos <= 0 || pos == -1)  /* Append */
      pos = ih->data->num_lin + 1;
    else if (pos > ih->data->num_lin + 1)
      pos = ih->data->num_lin + 1;

    iTableClearLinAttribs(ih, ih->data->num_lin + 1);
    iupTableMoveLinAttribs(ih, ih->data->num_lin + 1, pos);
    iupAttribSet(ih, "_IUPTABLE_IGNORE_SELECTION_CB", "1");
    iupdrvTableAddLin(ih, pos);
    iupAttribSet(ih, "_IUPTABLE_IGNORE_SELECTION_CB", NULL);
    iupdrvTableUpdateCellStyle(ih, 0, 0);
  }
  return 0;
}

static int iTableSetDelLinAttrib(Ihandle* ih, const char* value)
{
  int pos = 0;
  if (!ih->handle || ih->data->in_data_cb)
    return 0;

  if (iupStrToInt(value, &pos))
  {
    if (pos < 1 || pos > ih->data->num_lin)
      return 0;

    iupTableMoveLinAttribs(ih, pos, ih->data->num_lin);
    iTableClearLinAttribs(ih, ih->data->num_lin);
    iupAttribSet(ih, "_IUPTABLE_IGNORE_SELECTION_CB", "1");
    iupdrvTableDelLin(ih, pos);
    iupAttribSet(ih, "_IUPTABLE_IGNORE_SELECTION_CB", NULL);
    iupdrvTableUpdateCellStyle(ih, 0, 0);
  }
  return 0;
}

static int iTableSetAddColAttrib(Ihandle* ih, const char* value)
{
  int pos = 0, sort_col, sign;
  if (!ih->handle || ih->data->in_data_cb)
    return 0;

  if (iupStrToInt(value, &pos))
  {
    if (pos <= 0 || pos == -1)  /* Append */
      pos = ih->data->num_col + 1;
    else if (pos > ih->data->num_col + 1)
      pos = ih->data->num_col + 1;

    sort_col = iTableTakeSortSign(ih, &sign);
    iTableClearColAttribs(ih, ih->data->num_col + 1);
    iupTableMoveColAttribs(ih, ih->data->num_col + 1, pos);
    iupAttribSet(ih, "_IUPTABLE_IGNORE_SELECTION_CB", "1");
    iupdrvTableAddCol(ih, pos);
    iupAttribSet(ih, "_IUPTABLE_IGNORE_SELECTION_CB", NULL);
    iTableRestoreSortSign(ih, sort_col >= pos ? sort_col + 1 : sort_col, sign);
    iupdrvTableUpdateCellStyle(ih, 0, 0);
  }
  return 0;
}

static int iTableSetDelColAttrib(Ihandle* ih, const char* value)
{
  int pos = 0, sort_col, sign;
  if (!ih->handle || ih->data->in_data_cb)
    return 0;

  if (iupStrToInt(value, &pos))
  {
    if (pos < 1 || pos > ih->data->num_col)
      return 0;

    sort_col = iTableTakeSortSign(ih, &sign);
    iupTableMoveColAttribs(ih, pos, ih->data->num_col);
    iTableClearColAttribs(ih, ih->data->num_col);
    iupAttribSet(ih, "_IUPTABLE_IGNORE_SELECTION_CB", "1");
    iupdrvTableDelCol(ih, pos);
    iupAttribSet(ih, "_IUPTABLE_IGNORE_SELECTION_CB", NULL);
    if (sort_col != pos)
      iTableRestoreSortSign(ih, sort_col > pos ? sort_col - 1 : sort_col, sign);
    iupdrvTableUpdateCellStyle(ih, 0, 0);
  }
  return 0;
}

/* ========================================================================= */
/* Cell Value Attributes (L:C notation)                                     */
/* ========================================================================= */

static void iTableDataCbEnd(Ihandle* ih)
{
  if (iupObjectCheck(ih))
    ih->data->in_data_cb--;
}

char* iupTableGetCellValueCb(Ihandle* ih, int lin, int col)
{
  sIFnii value_cb = (sIFnii)IupGetCallback(ih, "VALUE_CB");
  char* value = NULL;
  if (value_cb)
  {
    ih->data->in_data_cb++;
    value = value_cb(ih, lin, col);
    iTableDataCbEnd(ih);
  }
  return value;
}

static char* iTableGetCellValue(Ihandle* ih, int lin, int col)
{
  if (iupAttribGetBoolean(ih, "VIRTUALMODE"))
    return iupTableGetCellValueCb(ih, lin, col);

  return iupdrvTableGetCellValue(ih, lin, col);
}

static char* iTableGetIdValueAttrib(Ihandle* ih, int lin, int col)
{
  if (!iupTableCheckCellPos(ih, lin, col))
    return NULL;

  if (!ih->handle)
    return NULL;

  return iTableGetCellValue(ih, lin, col);
}

static int iTableSetIdValueAttrib(Ihandle* ih, int lin, int col, const char* value)
{
  if (!iupTableCheckCellPos(ih, lin, col))
    return 0;

  if (!ih->handle)
    return 0;

  iupdrvTableSetCellValue(ih, lin, col, value);
  return 0;
}

/* ========================================================================= */
/* Image Support                                                             */
/* ========================================================================= */

int iupTableGetCellColorCb(Ihandle* ih, const char* cb_name, int lin, int col, int* r, int* g, int* b)
{
  IFniiIII cb = (IFniiIII)IupGetCallback(ih, cb_name);
  int ret;
  if (!cb)
    return 0;

  ih->data->in_data_cb++;
  ret = cb(ih, lin, col, r, g, b);
  iTableDataCbEnd(ih);
  return ret == IUP_DEFAULT;
}

static char* iTableGetCellColor(Ihandle* ih, const char* name, const char* cb_name, int lin, int col)
{
  char* color;

  if (lin > 0 && col > 0 && iupAttribGetBoolean(ih, "VIRTUALMODE"))
  {
    int r = 0, g = 0, b = 0;
    if (iupTableGetCellColorCb(ih, cb_name, lin, col, &r, &g, &b))
      return iupStrReturnRGB((unsigned char)r, (unsigned char)g, (unsigned char)b);
  }

  color = iupAttribGetId2(ih, name, lin, col);
  if (!color)
    color = iupAttribGetId2(ih, name, 0, col);
  if (!color)
    color = iupAttribGetId2(ih, name, lin, 0);
  return color;
}

char* iupTableGetCellBgColor(Ihandle* ih, int lin, int col)
{
  return iTableGetCellColor(ih, "BGCOLOR", "BGCOLOR_CB", lin, col);
}

char* iupTableGetCellFgColor(Ihandle* ih, int lin, int col)
{
  char* color = iTableGetCellColor(ih, "FGCOLOR", "FGCOLOR_CB", lin, col);
  if (!color && lin > 0)
    color = iupAttribGet(ih, "FGCOLOR");
  return color;
}

char* iupTableGetCellImageCb(Ihandle* ih, int lin, int col)
{
  sIFnii image_cb = (sIFnii)IupGetCallback(ih, "IMAGE_CB");
  char* image = NULL;
  if (image_cb)
  {
    ih->data->in_data_cb++;
    image = image_cb(ih, lin, col);
    iTableDataCbEnd(ih);
  }
  return image;
}

static char* iTableGetShowImageAttrib(Ihandle* ih)
{
  return iupStrReturnBoolean(ih->data->show_image);
}

static int iTableSetShowImageAttrib(Ihandle* ih, const char* value)
{
  if (ih->handle)
    return 0;

  if (iupStrBoolean(value))
    ih->data->show_image = 1;
  else
    ih->data->show_image = 0;

  return 0;
}

static char* iTableGetFitImageAttrib(Ihandle* ih)
{
  return iupStrReturnBoolean(ih->data->fit_image);
}

static int iTableSetFitImageAttrib(Ihandle* ih, const char* value)
{
  ih->data->fit_image = iupStrBoolean(value);
  return 0;
}

static int iTableSetImageAttribId2(Ihandle* ih, int lin, int col, const char* value)
{
  if (!ih->data->show_image)
    return 0;

  if (!iupTableCheckCellPos(ih, lin, col))
    return 0;

  if (!ih->handle)
    return 0;

  iupdrvTableSetCellImage(ih, lin, col, value);
  return 0;
}

/* ========================================================================= */
/* Column Attributes (TITLEn, ALIGNMENTn, WIDTHn)                           */
/* ========================================================================= */

static char* iTableSortSignStr(int sign)
{
  if (sign > 0)
    return "UP";
  if (sign < 0)
    return "DOWN";
  return "NO";
}

static char* iTableGetSortSignIdAttrib(Ihandle* ih, int col)
{
  if (col < 1 || col > ih->data->num_col)
    return NULL;

  if (!ih->handle)
  {
    char name[50];
    snprintf(name, sizeof(name), "SORTSIGN%d", col);
    return iupAttribGet(ih, name);
  }

  return iTableSortSignStr(iupdrvTableGetSortSign(ih, col));
}

static int iTableSetSortSignIdAttrib(Ihandle* ih, int col, const char* value)
{
  int sign = 0;

  if (col < 1 || col > ih->data->num_col)
    return 0;

  if (iupStrEqualNoCase(value, "UP"))
    sign = 1;
  else if (iupStrEqualNoCase(value, "DOWN"))
    sign = -1;

  if (!ih->handle)
  {
    char name[50];
    int i;

    /* only one column carries the sign */
    if (sign != 0)
    {
      for (i = 1; i <= ih->data->num_col; i++)
      {
        if (i != col)
        {
          snprintf(name, sizeof(name), "SORTSIGN%d", i);
          iupAttribSetStr(ih, name, NULL);
        }
      }
    }

    snprintf(name, sizeof(name), "SORTSIGN%d", col);
    iupAttribSetStr(ih, name, sign ? iTableSortSignStr(sign) : NULL);
    return 0;
  }

  iupdrvTableSetSortSign(ih, col, sign);
  return 0;
}

static char* iTableGetTitleIdAttrib(Ihandle* ih, int col)
{
  if (col < 1 || col > ih->data->num_col)
    return NULL;

  if (!ih->handle)
  {
    char name[50];
    snprintf(name, sizeof(name), "TITLE%d", col);
    return iupAttribGet(ih, name);
  }

  return iupdrvTableGetColTitle(ih, col);
}

static int iTableSetTitleIdAttrib(Ihandle* ih, int col, const char* value)
{
  if (col < 1 || col > ih->data->num_col)
    return 0;

  if (!ih->handle)
  {
    char name[50];
    snprintf(name, sizeof(name), "TITLE%d", col);
    iupAttribSetStr(ih, name, value);
    return 0;
  }

  iupdrvTableSetColTitle(ih, col, value);
  return 0;
}

static char* iTableGetWidthIdAttrib(Ihandle* ih, int col)
{
  char name[50];
  char* value;

  if (col < 1 || col > ih->data->num_col)
    return NULL;

  snprintf(name, sizeof(name), "WIDTH%d", col);
  value = iupAttribGet(ih, name);
  if (value)
    return value;

  if (ih->handle)
    return iupStrReturnInt(iupdrvTableGetColWidth(ih, col));

  return NULL;
}

static int iTableSetWidthIdAttrib(Ihandle* ih, int col, const char* value)
{
  int width;
  char name[50];

  if (col < 1 || col > ih->data->num_col)
  {
    return 0;
  }

  if (!iupStrToInt(value, &width))
  {
    return 0;
  }

  if (width < 0)
    width = 0;

  snprintf(name, sizeof(name), "WIDTH%d", col);
  iupAttribSetStr(ih, name, value);

  if (ih->handle)
  {
    iupdrvTableSetColWidth(ih, col, width);
  }

  return 0;
}

static char* iTableGetRasterWidthIdAttrib(Ihandle* ih, int col)
{
  char name[50];
  char* value;

  if (col < 1 || col > ih->data->num_col)
    return NULL;

  snprintf(name, sizeof(name), "RASTERWIDTH%d", col);
  value = iupAttribGet(ih, name);
  if (value)
    return value;

  snprintf(name, sizeof(name), "WIDTH%d", col);
  value = iupAttribGet(ih, name);
  if (value)
    return value;

  if (ih->handle)
    return iupStrReturnInt(iupdrvTableGetColWidth(ih, col));

  return NULL;
}

static int iTableSetRasterWidthIdAttrib(Ihandle* ih, int col, const char* value)
{
  return iTableSetWidthIdAttrib(ih, col, value);
}

/* ========================================================================= */
/* Selection Attributes                                                      */
/* ========================================================================= */

static void iTableGetFocusCell(Ihandle* ih, int* lin, int* col)
{
  *lin = 0;
  *col = 0;
  if (ih->data->num_lin < 1 || ih->data->num_col < 1)
    return;

  if (ih->handle)
    iupdrvTableGetFocusCell(ih, lin, col);
  if (*lin < 1 || *lin > ih->data->num_lin)
    *lin = 1;
  if (*col < 1 || *col > ih->data->num_col)
    *col = 1;
}

static char* iTableGetFocusCellAttrib(Ihandle* ih)
{
  int lin, col;

  if (!ih->handle)
  {
    char* value = iupAttribGet(ih, "FOCUSCELL");
    if (value)
      return value;
  }

  iTableGetFocusCell(ih, &lin, &col);
  return iupStrReturnIntInt(lin, col, ':');
}

static int iTableSetFocusCellAttrib(Ihandle* ih, const char* value)
{
  int lin, col;
  int num_parsed;

  if (value[0] == ':')
  {
    if (!iupStrToInt(value + 1, &col) || col < 1)
      return 0;

    if (ih->handle)
    {
      int current_lin, current_col;
      iTableGetFocusCell(ih, &current_lin, &current_col);
      lin = current_lin;
    }
    else
    {
      char* stored = iupAttribGet(ih, "FOCUSCELL");
      int stored_lin, stored_col;
      if (stored && iupStrToIntInt(stored, &stored_lin, &stored_col, ':') >= 1)
      {
        lin = stored_lin;
      }
      else
      {
        lin = 1;
      }
    }
  }
  else
  {
    num_parsed = iupStrToIntInt(value, &lin, &col, ':');

    if (num_parsed == 1)
    {
      if (ih->handle)
      {
        int current_lin, current_col;
        iTableGetFocusCell(ih, &current_lin, &current_col);
        col = current_col;
      }
      else
      {
        char* stored = iupAttribGet(ih, "FOCUSCELL");
        int stored_lin, stored_col;
        if (stored && iupStrToIntInt(stored, &stored_lin, &stored_col, ':') >= 1)
        {
          col = stored_col;
        }
        else
        {
          col = 1;
        }
      }
    }
    else if (num_parsed != 2)
    {
      return 0;
    }
  }

  if (!iupTableCheckCellPos(ih, lin, col))
    return 0;

  if (!ih->handle)
  {
    iupAttribSetStr(ih, "FOCUSCELL", value);
    return 0;
  }

  iupAttribSet(ih, "_IUPTABLE_IGNORE_SELECTION_CB", "1");
  iupdrvTableSetFocusCell(ih, lin, col);
  iupTableCellsCollapse(ih);
  iupAttribSet(ih, "_IUPTABLE_IGNORE_SELECTION_CB", NULL);
  return 0;
}

int iupTableCellsMode(Ihandle* ih)
{
  return iupStrEqualNoCase(iupAttribGetStr(ih, "SELECTIONMODE"), "CELLS");
}

void iupTableCellsGetRange(Ihandle* ih, int* lin1, int* col1, int* lin2, int* col2)
{
  int lin, col;

  *lin1 = *col1 = *lin2 = *col2 = 0;

  if (!ih->handle || !iupTableCellsMode(ih) || ih->data->num_lin == 0 || ih->data->num_col == 0)
    return;

  iTableGetFocusCell(ih, &lin, &col);

  if (!ih->data->cells_lin1)
  {
    *lin1 = *lin2 = lin;
    *col1 = *col2 = col;
    return;
  }

  *lin1 = ih->data->cells_lin1;
  *col1 = ih->data->cells_col1;
  *lin2 = ih->data->cells_lin2 > ih->data->num_lin ? ih->data->num_lin : ih->data->cells_lin2;
  *col2 = ih->data->cells_col2 > ih->data->num_col ? ih->data->num_col : ih->data->cells_col2;
  if (*lin1 > *lin2) *lin1 = *lin2;
  if (*col1 > *col2) *col1 = *col2;
}

int iupTableCellsIsSelected(Ihandle* ih, int lin, int col)
{
  int lin1, col1, lin2, col2;

  if (!iupTableCellsMode(ih))
    return 0;

  iupTableCellsGetRange(ih, &lin1, &col1, &lin2, &col2);
  return lin1 && lin >= lin1 && lin <= lin2 && col >= col1 && col <= col2;
}

static void iTableCellsSetRange(Ihandle* ih, int lin1, int col1, int lin2, int col2)
{
  int cur[4];
  IFniiii cb;

  if (!ih->handle || !iupTableCellsMode(ih))
    return;

  ih->data->cells_lin1 = lin1 < lin2 ? lin1 : lin2;
  ih->data->cells_lin2 = lin1 < lin2 ? lin2 : lin1;
  ih->data->cells_col1 = col1 < col2 ? col1 : col2;
  ih->data->cells_col2 = col1 < col2 ? col2 : col1;
  iupTableCellsGetRange(ih, &cur[0], &cur[1], &cur[2], &cur[3]);

  if (memcmp(ih->data->cells_last, cur, sizeof(cur)) == 0)
    return;
  memcpy(ih->data->cells_last, cur, sizeof(cur));

  iupdrvTableUpdateCellStyle(ih, 0, 0);

  if (iupAttribGet(ih, "_IUPTABLE_IGNORE_SELECTION_CB"))
    return;

  cb = (IFniiii)IupGetCallback(ih, "CELLSELECTION_CB");
  if (cb)
    cb(ih, cur[0], cur[1], cur[2], cur[3]);
}

void iupTableCellsCollapse(Ihandle* ih)
{
  if (iupAttribGet(ih, "_IUPTABLE_CELLS_KEEP") && ih->data->cells_lin1)
  {
    int lin1, col1, lin2, col2, lin, col;
    iupTableCellsGetRange(ih, &lin1, &col1, &lin2, &col2);
    iTableGetFocusCell(ih, &lin, &col);
    if (lin >= lin1 && lin <= lin2 && col >= col1 && col <= col2)
      return;
  }
  iTableCellsSetRange(ih, 0, 0, 0, 0);
}

int iupTableRightClickKeepsSelection(Ihandle* ih, int lin)
{
  return iupStrEqualNoCase(iupAttribGetStr(ih, "SELECTIONMODE"), "MULTIPLE") && iupdrvTableIsLinSelected(ih, lin);
}

void iupTableRightClickBegin(Ihandle* ih, int lin)
{
  iupAttribSet(ih, "_IUPTABLE_CELLS_KEEP", "1");

  if (iupTableRightClickKeepsSelection(ih, lin))
  {
    int count;
    int* lins = iupdrvTableGetSelectedLins(ih, &count);
    iupAttribSet(ih, "_IUPTABLE_KEEP_LINS", (char*)lins);
    iupAttribSetInt(ih, "_IUPTABLE_KEEP_COUNT", count);
  }
}

void iupTableRightClickEnd(Ihandle* ih)
{
  int* lins = (int*)iupAttribGet(ih, "_IUPTABLE_KEEP_LINS");

  iupAttribSet(ih, "_IUPTABLE_CELLS_KEEP", NULL);

  if (lins)
  {
    int i, count = iupAttribGetInt(ih, "_IUPTABLE_KEEP_COUNT");
    for (i = 0; i < count; i++)
      iupdrvTableSelectLin(ih, lins[i], 1);

    iupAttribSet(ih, "_IUPTABLE_KEEP_LINS", NULL);
    iupAttribSet(ih, "_IUPTABLE_KEEP_COUNT", NULL);
    free(lins);
  }
}

void iupTableCellsExtendTo(Ihandle* ih, int lin, int col)
{
  int focus_lin, focus_col;

  if (!ih->handle || !iupTableCellsMode(ih) || !iupTableCheckCellPos(ih, lin, col))
    return;

  iTableGetFocusCell(ih, &focus_lin, &focus_col);
  iTableCellsSetRange(ih, focus_lin, focus_col, lin, col);
}

void iupTableCellsExtendBy(Ihandle* ih, int dlin, int dcol)
{
  int lin1, col1, lin2, col2, focus_lin, focus_col, far_lin, far_col;

  if (!ih->handle || !iupTableCellsMode(ih))
    return;

  iupTableCellsGetRange(ih, &lin1, &col1, &lin2, &col2);
  if (!lin1)
    return;

  iTableGetFocusCell(ih, &focus_lin, &focus_col);
  far_lin = (focus_lin == lin1) ? lin2 : lin1;
  far_col = (focus_col == col1) ? col2 : col1;

  far_lin += dlin;
  far_col += dcol;
  if (far_lin < 1) far_lin = 1;
  if (far_col < 1) far_col = 1;
  if (far_lin > ih->data->num_lin) far_lin = ih->data->num_lin;
  if (far_col > ih->data->num_col) far_col = ih->data->num_col;

  iTableCellsSetRange(ih, focus_lin, focus_col, far_lin, far_col);
  iupdrvTableScrollToCell(ih, far_lin, far_col);
}

void iupTableCellsSelectAll(Ihandle* ih)
{
  if (!ih->handle || !iupTableCellsMode(ih) || ih->data->num_lin == 0 || ih->data->num_col == 0)
    return;

  iTableCellsSetRange(ih, 1, 1, ih->data->num_lin, ih->data->num_col);
}

char* iupTableCellsBgColor(void)
{
  char* color = IupGetGlobal("TXTHLCOLOR");
  return color ? color : "0 120 215";
}

char* iupTableGetAlternateColor(Ihandle* ih, int lin)
{
  unsigned char r, g, b;
  char* color;

  if (!iupAttribGetBoolean(ih, "ALTERNATEROWS"))
    return NULL;

  if (lin % 2 != 0)
    return iupAttribGet(ih, "ODDROWCOLOR");

  color = iupAttribGet(ih, "EVENROWCOLOR");
  if (color || !iupStrToRGB(iupAttribGetStr(ih, "BGCOLOR"), &r, &g, &b))
    return color;

  if ((r * 299 + g * 587 + b * 114) / 1000 < 128)
  {
    r += ((255 - r) * 6) / 100;
    g += ((255 - g) * 6) / 100;
    b += ((255 - b) * 6) / 100;
  }
  else
  {
    r -= (r * 6) / 100;
    g -= (g * 6) / 100;
    b -= (b * 6) / 100;
  }

  return iupStrReturnRGB(r, g, b);
}

char* iupTableCellsFgColor(void)
{
  unsigned char r, g, b;
  if (iupStrToRGB(iupTableCellsBgColor(), &r, &g, &b) && (r * 299 + g * 587 + b * 114) / 1000 > 127)
    return "0 0 0";
  return "255 255 255";
}

static char* iTableGetSelectedCellsAttrib(Ihandle* ih)
{
  int lin1, col1, lin2, col2;

  iupTableCellsGetRange(ih, &lin1, &col1, &lin2, &col2);
  if (!lin1)
    return NULL;

  return iupStrReturnStrf("%d:%d-%d:%d", lin1, col1, lin2, col2);
}

static int iTableSetSelectedCellsAttrib(Ihandle* ih, const char* value)
{
  int lin1, col1, lin2, col2;

  if (!ih->handle || !value || !iupTableCellsMode(ih))
    return 0;

  if (sscanf(value, "%d:%d-%d:%d", &lin1, &col1, &lin2, &col2) != 4)
    return 0;

  if (!iupTableCheckCellPos(ih, lin1, col1) || !iupTableCheckCellPos(ih, lin2, col2))
    return 0;

  iupAttribSet(ih, "_IUPTABLE_IGNORE_SELECTION_CB", "1");
  iupdrvTableSetFocusCell(ih, lin1, col1);
  iTableCellsSetRange(ih, lin1, col1, lin2, col2);
  iupAttribSet(ih, "_IUPTABLE_IGNORE_SELECTION_CB", NULL);
  iupdrvTableScrollToCell(ih, lin2, col2);
  return 0;
}

static char* iTableGetSelectedIdAttrib(Ihandle* ih, int lin)
{
  if (!ih->handle || lin < 1 || lin > ih->data->num_lin)
    return NULL;

  if (iupTableCellsMode(ih))
  {
    int lin1, col1, lin2, col2;
    iupTableCellsGetRange(ih, &lin1, &col1, &lin2, &col2);
    return iupStrReturnBoolean(lin1 && lin >= lin1 && lin <= lin2);
  }

  return iupStrReturnBoolean(iupdrvTableIsLinSelected(ih, lin));
}

static int iTableSetSelectedIdAttrib(Ihandle* ih, int lin, const char* value)
{
  if (!ih->handle || lin < 1 || lin > ih->data->num_lin)
    return 0;

  if (iupStrEqualNoCase(iupAttribGetStr(ih, "SELECTIONMODE"), "NONE") || iupTableCellsMode(ih))
    return 0;

  iupAttribSet(ih, "_IUPTABLE_IGNORE_SELECTION_CB", "1");
  iupdrvTableSelectLin(ih, lin, iupStrBoolean(value));
  iupAttribSet(ih, "_IUPTABLE_IGNORE_SELECTION_CB", NULL);
  return 0;
}

static char* iTableGetSelectedLinesAttrib(Ihandle* ih)
{
  int* lins;
  int count, i;
  char* str;

  if (!ih->handle || ih->data->num_lin == 0)
    return NULL;

  str = iupStrGetMemory(ih->data->num_lin + 1);
  memset(str, '-', ih->data->num_lin);
  str[ih->data->num_lin] = 0;

  if (iupTableCellsMode(ih))
  {
    int lin1, col1, lin2, col2;
    iupTableCellsGetRange(ih, &lin1, &col1, &lin2, &col2);
    if (lin1)
      memset(str + lin1 - 1, '+', lin2 - lin1 + 1);
    return str;
  }

  lins = iupdrvTableGetSelectedLins(ih, &count);
  if (lins)
  {
    for (i = 0; i < count; i++)
    {
      if (lins[i] >= 1 && lins[i] <= ih->data->num_lin)
        str[lins[i] - 1] = '+';
    }
    free(lins);
  }

  return str;
}

static int iTableSetSelectedLinesAttrib(Ihandle* ih, const char* value)
{
  int count, lin;

  if (!ih->handle || !value)
    return 0;

  if (!iupStrEqualNoCase(iupAttribGetStr(ih, "SELECTIONMODE"), "MULTIPLE"))
    return 0;

  count = (int)strlen(value);
  if (count > ih->data->num_lin)
    count = ih->data->num_lin;

  iupAttribSet(ih, "_IUPTABLE_IGNORE_SELECTION_CB", "1");

  for (lin = 1; lin <= count; lin++)
    iupdrvTableSelectLin(ih, lin, value[lin - 1] == '+');

  iupAttribSet(ih, "_IUPTABLE_IGNORE_SELECTION_CB", NULL);
  return 0;
}

static char* iTableGetValueAttrib(Ihandle* ih)
{
  if (!ih->handle)
    return NULL;

  int lin, col;
  iTableGetFocusCell(ih, &lin, &col);

  if (!iupTableCheckCellPos(ih, lin, col))
    return NULL;

  return iTableGetCellValue(ih, lin, col);
}

static int iTableSetValueAttrib(Ihandle* ih, const char* value)
{
  if (!ih->handle)
    return 0;

  int lin, col;
  iTableGetFocusCell(ih, &lin, &col);

  if (!iupTableCheckCellPos(ih, lin, col))
    return 0;

  iupdrvTableSetCellValue(ih, lin, col, value);
  return 0;
}

/* ========================================================================= */
/* Scrolling Attributes                                                      */
/* ========================================================================= */

static void iTableStoreOrigin(Ihandle* ih)
{
  int lin = 0, col = 0;
  iupdrvTableGetOrigin(ih, &lin, &col);
  iupAttribSetInt(ih, "_IUPTABLE_ORIGIN_LIN", lin);
  iupAttribSetInt(ih, "_IUPTABLE_ORIGIN_COL", col);
}

void iupTableScrollDone(Ihandle* ih)
{
  iupAttribSet(ih, "_IUPTABLE_SCROLL_PENDING", NULL);
  iupAttribSet(ih, "_IUPTABLE_IGNORE_SCROLL", NULL);
  iTableStoreOrigin(ih);
}

void iupTableNotifyScroll(Ihandle* ih)
{
  IFnii cb;
  int lin = 0, col = 0;

  if (!ih->handle || iupAttribGet(ih, "_IUPTABLE_IGNORE_SCROLL"))
    return;

  iupdrvTableGetOrigin(ih, &lin, &col);
  if (lin < 1 || col < 1)
    return;

  if (!iupAttribGet(ih, "_IUPTABLE_ORIGIN_LIN"))
  {
    iupAttribSetInt(ih, "_IUPTABLE_ORIGIN_LIN", lin);
    iupAttribSetInt(ih, "_IUPTABLE_ORIGIN_COL", col);
    return;
  }

  if (lin == iupAttribGetInt(ih, "_IUPTABLE_ORIGIN_LIN") && col == iupAttribGetInt(ih, "_IUPTABLE_ORIGIN_COL"))
    return;

  iupAttribSetInt(ih, "_IUPTABLE_ORIGIN_LIN", lin);
  iupAttribSetInt(ih, "_IUPTABLE_ORIGIN_COL", col);

  cb = (IFnii)IupGetCallback(ih, "SCROLLTOP_CB");
  if (cb && cb(ih, lin, col) == IUP_CLOSE)
    IupExitLoop();
}

static int iTableSetShowAttrib(Ihandle* ih, const char* value)
{
  int lin, col;

  if (!ih->handle)
    return 0;

  if (iupStrToIntInt(value, &lin, &col, ':') != 2)
    return 0;

  if (!iupTableCheckCellPos(ih, lin, col))
    return 0;

  iupAttribSet(ih, "_IUPTABLE_IGNORE_SCROLL", "1");
  iupdrvTableScrollToCell(ih, lin, col);
  if (!iupAttribGet(ih, "_IUPTABLE_SCROLL_PENDING"))
    iupTableScrollDone(ih);
  return 0;
}

static int iTableSetOriginAttrib(Ihandle* ih, const char* value)
{
  int lin = 0, col = 0;
  const char* sep;

  if (!ih->handle || !value)
    return 0;

  sep = strchr(value, ':');
  if (!sep)
    return 0;

  if (value[0] != '*' && (!iupStrToInt(value, &lin) || lin < 1 || lin > ih->data->num_lin))
    return 0;
  if (sep[1] != '*' && (!iupStrToInt(sep + 1, &col) || col < 1 || col > ih->data->num_col))
    return 0;
  if (lin == 0 && col == 0)
    return 0;

  iupAttribSet(ih, "_IUPTABLE_IGNORE_SCROLL", "1");
  iupdrvTableSetOrigin(ih, lin, col);
  if (!iupAttribGet(ih, "_IUPTABLE_SCROLL_PENDING"))
    iupTableScrollDone(ih);
  return 0;
}

static char* iTableGetOriginAttrib(Ihandle* ih)
{
  int lin = 0, col = 0;

  if (!ih->handle)
    return NULL;

  iupdrvTableGetOrigin(ih, &lin, &col);
  if (lin < 1 || col < 1)
    return NULL;

  return iupStrReturnIntInt(lin, col, ':');
}

static int iTableSetRedrawAttrib(Ihandle* ih, const char* value)
{
  (void)value;
  if (ih->handle)
    iupdrvTableRedraw(ih);
  return 0;
}

static int iTableSetStyleAttrib(Ihandle* ih, const char* name, int lin, int col, const char* value)
{
  if (!ih->handle)
    return 1;

  if (lin == IUP_INVALID_ID && col == IUP_INVALID_ID)
  {
    if (iupAttribGet(ih, name) != value)
      iupAttribSetStr(ih, name, value);
    iupdrvTableUpdateCellStyle(ih, 0, 0);
    return 1;
  }

  if (iupAttribGetId2(ih, name, lin, col) != value)
    iupAttribSetStrId2(ih, name, lin, col, value);
  iupdrvTableUpdateCellStyle(ih, lin < 0 ? 0 : lin, col < 0 ? 0 : col);
  return 1;
}

static int iTableSetBgColorAttrib(Ihandle* ih, int lin, int col, const char* value)
{
  return iTableSetStyleAttrib(ih, "BGCOLOR", lin, col, value);
}

static int iTableSetFgColorAttrib(Ihandle* ih, int lin, int col, const char* value)
{
  return iTableSetStyleAttrib(ih, "FGCOLOR", lin, col, value);
}

static int iTableSetAlternateRowsAttrib(Ihandle* ih, const char* value)
{
  return iTableSetStyleAttrib(ih, "ALTERNATEROWS", IUP_INVALID_ID, IUP_INVALID_ID, value);
}

static int iTableSetEvenRowColorAttrib(Ihandle* ih, const char* value)
{
  return iTableSetStyleAttrib(ih, "EVENROWCOLOR", IUP_INVALID_ID, IUP_INVALID_ID, value);
}

static int iTableSetOddRowColorAttrib(Ihandle* ih, const char* value)
{
  return iTableSetStyleAttrib(ih, "ODDROWCOLOR", IUP_INVALID_ID, IUP_INVALID_ID, value);
}

static int iTableSetAlignmentAttrib(Ihandle* ih, int col, const char* value)
{
  if (!ih->handle)
    return 1;

  if (iupAttribGetId(ih, "ALIGNMENT", col) != value)
    iupAttribSetStrId(ih, "ALIGNMENT", col, value);
  iupdrvTableUpdateCellStyle(ih, 0, col < 0 ? 0 : col);
  return 1;
}

static int iTableSetFontAttrib(Ihandle* ih, int lin, int col, const char* value)
{
  if (lin == IUP_INVALID_ID && col == IUP_INVALID_ID)
  {
    if (!value)
      value = IupGetGlobal("DEFAULTFONT");
    return iupdrvSetFontAttrib(ih, value);
  }

  return iTableSetStyleAttrib(ih, "FONT", lin, col, value);
}

/* ========================================================================= */
/* Display Attributes                                                        */
/* ========================================================================= */

static int iTableSetShowGridAttrib(Ihandle* ih, const char* value)
{
  if (ih->handle)
  {
    int show = iupStrBoolean(value);
    iupdrvTableSetShowGrid(ih, show);
  }
  return 1;
}

/* ========================================================================= */
/* IupTable Class Methods                                                    */
/* ========================================================================= */

static int iTableCreateMethod(Ihandle* ih, void** params)
{
  (void)params;

  ih->data = iupALLOCCTRLDATA();

  ih->data->num_lin = 0;
  ih->data->num_col = 0;
  ih->data->sortable = 0;
  ih->data->allow_reorder = 0;
  ih->data->user_resize = 0;
  ih->data->stretch_last = 1;
  ih->data->show_image = 0;
  ih->data->fit_image = 1;

  ih->expand = IUP_EXPAND_BOTH;

  return IUP_NOERROR;
}

static int iTableSetExpandAttrib(Ihandle* ih, const char* value)
{
  iupAttribSet(ih, "_IUPTABLE_USEREXPAND", value ? "1" : NULL);
  return iupBaseSetExpandAttrib(ih, value);
}

static void iTableComputeNaturalSizeMethod(Ihandle* ih, int* w, int* h, int* children_expand)
{
  int natural_w = 0, natural_h = 0;
  int charwidth, charheight;
  int col;
  int visiblecolumns, visiblelines;
  int max_col, visible_lines;

  iupdrvFontGetCharSize(ih, &charwidth, &charheight);

  visiblecolumns = iupAttribGetInt(ih, "VISIBLECOLUMNS");
  visiblelines = iupAttribGetInt(ih, "VISIBLELINES");

  if (!iupAttribGet(ih, "_IUPTABLE_USEREXPAND"))
  {
    if (visiblelines > 0)
      ih->expand &= ~IUP_EXPAND_HEIGHT;
    if (visiblecolumns > 0)
      ih->expand &= ~IUP_EXPAND_WIDTH;
  }

  *children_expand = ih->expand;

  if (visiblecolumns > 0 && ih->data->num_col > 0)
    max_col = (visiblecolumns < ih->data->num_col) ? visiblecolumns : ih->data->num_col;
  else
    max_col = ih->data->num_col;

  if (max_col > 0)
  {
    for (col = 1; col <= max_col; col++)
    {
      int col_width = 0;
      char* value;

      char name[50];
      snprintf(name, sizeof(name), "RASTERWIDTH%d", col);
      value = iupAttribGet(ih, name);
      if (value)
      {
        int success = iupStrToInt(value, &col_width);
        if (success && col_width > 0)
        {
          natural_w += col_width;
          continue;
        }
      }

      snprintf(name, sizeof(name), "WIDTH%d", col);
      value = iupAttribGet(ih, name);
      if (value)
      {
        int success = iupStrToInt(value, &col_width);
        if (success && col_width > 0)
        {
          natural_w += col_width;
          continue;
        }
      }

      col_width = 100;
      natural_w += col_width;
    }
  }
  else
  {
    natural_w = 80 * charwidth;
  }

  if (visiblelines > 0)
    visible_lines = visiblelines;
  else
    visible_lines = 8;

  int row_height = iupdrvTableGetRowHeight(ih);
  int header_height = iupdrvTableGetHeaderHeight(ih);

  natural_h = header_height + (row_height * visible_lines);

  int grid_lines = 0;
  int dummy_column = 0;

  char* showgrid = iupAttribGetStr(ih, "SHOWGRID");
  if (iupStrBoolean(showgrid) && max_col > 0)
    grid_lines = max_col - 1;

  if (!ih->data->stretch_last)
  {
    dummy_column = 1; /* GTK3/GTK4 add 1px dummy column when STRETCHLAST=NO */
  }
  else if (ih->data->num_col > 0)
  {
    char name[50];
    snprintf(name, sizeof(name), "RASTERWIDTH%d", ih->data->num_col);
    char* width_str = iupAttribGet(ih, name);
    if (!width_str)
    {
      snprintf(name, sizeof(name), "WIDTH%d", ih->data->num_col);
      width_str = iupAttribGet(ih, name);
    }
    int width = 0;
    if (width_str && iupStrToInt(width_str, &width) && width > 0)
    {
      dummy_column = 1;
    }
  }

  natural_w += grid_lines + dummy_column;

  iupdrvTableAddBorders(ih, &natural_w, &natural_h);

  *w = natural_w;
  *h = natural_h;
}

static char* iTableGetSortableAttrib(Ihandle* ih)
{
  return iupStrReturnBoolean(ih->data->sortable);
}

static int iTableSetSortableAttrib(Ihandle* ih, const char* value)
{
  if (iupStrBoolean(value))
    ih->data->sortable = 1;
  else
    ih->data->sortable = 0;
  return 0;
}

int iupTableCallDragDropCb(Ihandle* ih, int drag_id, int drop_id, int* is_ctrl)
{
  IFniiii cbDragDrop = (IFniiii)IupGetCallback(ih, "DRAGDROP_CB");
  int is_shift = 0;
  char key[5];
  iupdrvGetKeyState(key);
  if (key[0] == 'S')
    is_shift = 1;
  if (key[1] == 'C')
    *is_ctrl = 1;
  else
    *is_ctrl = 0;

  /* ignore a drop that will do nothing */
  if ((*is_ctrl) == 0 && (drag_id + 1 == drop_id || drag_id == drop_id))
    return IUP_DEFAULT;
  if ((*is_ctrl) != 0 && drag_id == drop_id)
    return IUP_DEFAULT;

  drag_id++;
  if (drop_id < 0)
    drop_id = -1;
  else
    drop_id++;

  if (cbDragDrop)
    return cbDragDrop(ih, drag_id, drop_id, is_shift, *is_ctrl);  /* starts at 1 */

  return IUP_CONTINUE;  /* move/copy by default when no callback */
}

void iupTableCallMultiSelectionCb(Ihandle* ih)
{
  IFnIi cb;
  int* lins;
  int count;

  if (iupAttribGet(ih, "_IUPTABLE_IGNORE_SELECTION_CB") || iupAttribGet(ih, "_IUPTABLE_KEEP_LINS"))
    return;

  if (!iupStrEqualNoCase(iupAttribGetStr(ih, "SELECTIONMODE"), "MULTIPLE"))
    return;

  cb = (IFnIi)IupGetCallback(ih, "MULTISELECTION_CB");
  if (!cb)
    return;

  lins = iupdrvTableGetSelectedLins(ih, &count);
  cb(ih, lins, count);

  if (lins)
    free(lins);
}

static char* iTableGetShowDragDropAttrib(Ihandle* ih)
{
  return iupStrReturnBoolean(ih->data->show_dragdrop);
}

static int iTableSetShowDragDropAttrib(Ihandle* ih, const char* value)
{
  if (ih->handle)  /* creation-only */
    return 0;
  ih->data->show_dragdrop = iupStrBoolean(value) ? 1 : 0;
  return 0;
}

static char* iTableGetAllowReorderAttrib(Ihandle* ih)
{
  return iupStrReturnBoolean(ih->data->allow_reorder);
}

static int iTableSetAllowReorderAttrib(Ihandle* ih, const char* value)
{
  if (iupStrBoolean(value))
    ih->data->allow_reorder = 1;
  else
    ih->data->allow_reorder = 0;
  return 0;
}

static char* iTableGetUserResizeAttrib(Ihandle* ih)
{
  return iupStrReturnBoolean(ih->data->user_resize);
}

static int iTableSetUserResizeAttrib(Ihandle* ih, const char* value)
{
  if (iupStrBoolean(value))
    ih->data->user_resize = 1;
  else
    ih->data->user_resize = 0;
  return 0;
}

static char* iTableGetStretchLastAttrib(Ihandle* ih)
{
  return iupStrReturnBoolean(ih->data->stretch_last);
}

static int iTableSetStretchLastAttrib(Ihandle* ih, const char* value)
{
  if (iupStrBoolean(value))
    ih->data->stretch_last = 1;
  else
    ih->data->stretch_last = 0;
  return 0;
}

static void iTableDestroyMethod(Ihandle* ih)
{
  (void)ih;
}

/* ========================================================================= */
/* IupTable Class Registration                                              */
/* ========================================================================= */

Iclass* iupTableNewClass(void)
{
  Iclass* ic = iupClassNew(NULL);

  ic->name = "table";
  ic->format = NULL;
  ic->nativetype = IUP_TYPECONTROL;
  ic->childtype = IUP_CHILDNONE;
  ic->is_interactive = 1;
  ic->has_attrib_id = 2;

  ic->New = iupTableNewClass;
  ic->Create = iTableCreateMethod;
  ic->Destroy = iTableDestroyMethod;
  ic->ComputeNaturalSize = iTableComputeNaturalSizeMethod;
  ic->LayoutUpdate = iupdrvBaseLayoutUpdateMethod;

  /* IupTable Callbacks */
  iupClassRegisterCallback(ic, "CLICK_CB", "iis");
  iupClassRegisterCallback(ic, "RIGHTCLICK_CB", "ii");
  iupClassRegisterCallback(ic, "ENTERITEM_CB", "ii");
  iupClassRegisterCallback(ic, "SORT_CB", "i");
  iupClassRegisterCallback(ic, "VALUECHANGED_CB", "ii");
  iupClassRegisterCallback(ic, "EDITBEGIN_CB", "ii");
  iupClassRegisterCallback(ic, "EDITEND_CB", "iisi");
  iupClassRegisterCallback(ic, "EDITCHANGED_CB", "iis");
  iupClassRegisterCallback(ic, "VALUE_CB", "ii=s");
  iupClassRegisterCallback(ic, "IMAGE_CB", "ii=s");
  iupClassRegisterCallback(ic, "REORDER_CB", "ii");
  iupClassRegisterCallback(ic, "DRAGDROP_CB", "iiii");
  iupClassRegisterCallback(ic, "MULTISELECTION_CB", "Ii");
  iupClassRegisterCallback(ic, "CELLSELECTION_CB", "iiii");
  iupClassRegisterCallback(ic, "SCROLLTOP_CB", "ii");
  iupClassRegisterCallback(ic, "BGCOLOR_CB", "iiIII");
  iupClassRegisterCallback(ic, "FGCOLOR_CB", "iiIII");

  /* Common Callbacks */
  iupBaseRegisterCommonCallbacks(ic);

  /* Common */
  iupBaseRegisterCommonAttrib(ic);

  /* Visual */
  iupBaseRegisterVisualAttrib(ic);

  /* Drag & Drop */
  iupdrvRegisterDragDropAttrib(ic);

  /* Common attributes */
  iupClassRegisterAttribute(ic, "NUMLIN", iTableGetNumLinAttrib, iTableSetNumLinAttrib, NULL, NULL, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "NUMCOL", iTableGetNumColAttrib, iTableSetNumColAttrib, NULL, NULL, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "COUNT", iTableGetCountAttrib, NULL, NULL, NULL, IUPAF_READONLY | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);

  /* Overwrite common attributes */
  iupClassRegisterAttribute(ic, "EXPAND", iupBaseGetExpandAttrib, iTableSetExpandAttrib, IUPAF_SAMEASSYSTEM, "YES", IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);

  /* Action attributes */
  iupClassRegisterAttribute(ic, "ADDLIN", NULL, iTableSetAddLinAttrib, NULL, NULL, IUPAF_NOT_MAPPED | IUPAF_WRITEONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "DELLIN", NULL, iTableSetDelLinAttrib, NULL, NULL, IUPAF_NOT_MAPPED | IUPAF_WRITEONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "ADDCOL", NULL, iTableSetAddColAttrib, NULL, NULL, IUPAF_NOT_MAPPED | IUPAF_WRITEONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "DELCOL", NULL, iTableSetDelColAttrib, NULL, NULL, IUPAF_NOT_MAPPED | IUPAF_WRITEONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SHOW", NULL, iTableSetShowAttrib, NULL, NULL, IUPAF_WRITEONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "ORIGIN", iTableGetOriginAttrib, iTableSetOriginAttrib, NULL, NULL, IUPAF_NO_SAVE | IUPAF_NO_DEFAULTVALUE | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "REDRAW", NULL, iTableSetRedrawAttrib, NULL, NULL, IUPAF_WRITEONLY | IUPAF_NO_INHERIT);

  /* Cell value (L:C notation) */
  iupClassRegisterAttributeId2(ic, "IDVALUE", iTableGetIdValueAttrib, iTableSetIdValueAttrib, IUPAF_NO_INHERIT);

  /* Column attributes with ID */
  iupClassRegisterAttributeId(ic, "TITLE", iTableGetTitleIdAttrib, iTableSetTitleIdAttrib, IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "WIDTH", iTableGetWidthIdAttrib, iTableSetWidthIdAttrib, IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "RASTERWIDTH", iTableGetRasterWidthIdAttrib, iTableSetRasterWidthIdAttrib, IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "SORTSIGN", iTableGetSortSignIdAttrib, iTableSetSortSignIdAttrib, IUPAF_NO_INHERIT);

  /* Selection attributes */
  iupClassRegisterAttribute(ic, "FOCUSCELL", iTableGetFocusCellAttrib, iTableSetFocusCellAttrib, IUPAF_SAMEASSYSTEM, "1:1", IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "VALUE", iTableGetValueAttrib, iTableSetValueAttrib, NULL, NULL, IUPAF_NO_SAVE | IUPAF_NO_DEFAULTVALUE | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SELECTIONMODE", NULL, NULL, IUPAF_SAMEASSYSTEM, "SINGLE", IUPAF_NO_INHERIT);  /* NONE, SINGLE, MULTIPLE */
  iupClassRegisterAttributeId(ic, "SELECTED", iTableGetSelectedIdAttrib, iTableSetSelectedIdAttrib, IUPAF_NO_SAVE | IUPAF_NO_DEFAULTVALUE | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SELECTEDLINES", iTableGetSelectedLinesAttrib, iTableSetSelectedLinesAttrib, NULL, NULL, IUPAF_NO_SAVE | IUPAF_NO_DEFAULTVALUE | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SELECTEDCELLS", iTableGetSelectedCellsAttrib, iTableSetSelectedCellsAttrib, NULL, NULL, IUPAF_NO_SAVE | IUPAF_NO_DEFAULTVALUE | IUPAF_NO_INHERIT);

  /* Display attributes */
  iupClassRegisterAttribute(ic, "SHOWGRID", NULL, iTableSetShowGridAttrib, IUPAF_SAMEASSYSTEM, "YES", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FOCUSFEEDBACK", NULL, NULL, IUPAF_SAMEASSYSTEM, "YES", IUPAF_NO_INHERIT);

  /* Editing attributes */
  iupClassRegisterAttribute(ic, "EDITABLE", NULL, NULL, NULL, NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "EDITABLE", NULL, NULL, IUPAF_NO_INHERIT);  /* Per-column EDITABLE */

  /* Table, per-cell (L:C), per-row (L:0) and per-column (0:C) style */
  iupClassRegisterAttributeId2(ic, "BGCOLOR", NULL, iTableSetBgColorAttrib, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterReplaceAttribDef(ic, "BGCOLOR", IUPAF_SAMEASSYSTEM, "TXTBGCOLOR");
  iupClassRegisterAttributeId2(ic, "FGCOLOR", NULL, iTableSetFgColorAttrib, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterReplaceAttribDef(ic, "FGCOLOR", IUPAF_SAMEASSYSTEM, "TXTFGCOLOR");
  iupClassRegisterAttributeId2(ic, "FONT", NULL, iTableSetFontAttrib, IUPAF_NOT_MAPPED | IUPAF_NO_SAVE);
  iupClassRegisterReplaceAttribDef(ic, "FONT", IUPAF_SAMEASSYSTEM, "DEFAULTFONT");

  /* Cell alignment attributes */
  iupClassRegisterAttributeId(ic, "ALIGNMENT", NULL, iTableSetAlignmentAttrib, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);  /* Per-column alignment: ALEFT, ACENTER, ARIGHT */

  /* Sorting attributes - driver will replace SET handler to update native widget */
  iupClassRegisterAttribute(ic, "SORTABLE", iTableGetSortableAttrib, iTableSetSortableAttrib, NULL, NULL, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);  /* Enable/disable column sorting: YES, NO */

  /* Column reordering attributes - driver will replace SET handler to update native widget */
  iupClassRegisterAttribute(ic, "ALLOWREORDER", iTableGetAllowReorderAttrib, iTableSetAllowReorderAttrib, NULL, NULL, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);  /* Enable/disable column reordering via drag-and-drop: YES, NO */
  iupClassRegisterAttribute(ic, "SHOWDRAGDROP", iTableGetShowDragDropAttrib, iTableSetShowDragDropAttrib, NULL, NULL, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);  /* Enable/disable interactive row drag-reorder (creation-only): YES, NO */

  /* Column resizing attributes */
  iupClassRegisterAttribute(ic, "USERRESIZE", iTableGetUserResizeAttrib, iTableSetUserResizeAttrib, NULL, NULL, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);  /* Enable/disable user column resizing: YES, NO */

  /* Last column stretching attribute (MAP-ONLY: must be set before mapping) */
  iupClassRegisterAttribute(ic, "STRETCHLAST", iTableGetStretchLastAttrib, iTableSetStretchLastAttrib, IUPAF_SAMEASSYSTEM, "YES", IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);  /* Enable/disable last column stretching to fill space: YES, NO */

  /* Alternating row color attributes */
  iupClassRegisterAttribute(ic, "ALTERNATEROWS", NULL, iTableSetAlternateRowsAttrib, IUPAF_SAMEASSYSTEM, "NO", IUPAF_NO_INHERIT);  /* Enable/disable alternating row colors: YES, NO */
  iupClassRegisterAttribute(ic, "EVENROWCOLOR", NULL, iTableSetEvenRowColorAttrib, NULL, NULL, IUPAF_NO_INHERIT);  /* Background color for even rows */
  iupClassRegisterAttribute(ic, "ODDROWCOLOR", NULL, iTableSetOddRowColorAttrib, NULL, NULL, IUPAF_NO_INHERIT);   /* Background color for odd rows */

  /* Virtual mode attributes */
  iupClassRegisterAttribute(ic, "VIRTUALMODE", NULL, NULL, IUPAF_SAMEASSYSTEM, "NO", IUPAF_NO_INHERIT); /* Enable/disable virtual mode for large datasets: YES, NO */

  /* Image attributes */
  iupClassRegisterAttribute(ic, "SHOWIMAGE", iTableGetShowImageAttrib, iTableSetShowImageAttrib, NULL, NULL, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FITIMAGE", iTableGetFitImageAttrib, iTableSetFitImageAttrib, IUPAF_SAMEASSYSTEM, "YES", IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId2(ic, "IMAGE", NULL, iTableSetImageAttribId2, IUPAF_IHANDLENAME|IUPAF_WRITEONLY|IUPAF_NO_INHERIT);

  /* Visible size attributes (for natural size calculation) */
  iupClassRegisterAttribute(ic, "VISIBLECOLUMNS", NULL, NULL, NULL, NULL, IUPAF_NO_INHERIT);  /* Number of columns to display in natural size */
  iupClassRegisterAttribute(ic, "VISIBLELINES", NULL, NULL, NULL, NULL, IUPAF_NO_INHERIT);    /* Number of data rows to display in natural size */

  /* Driver-specific attribute registration */
  iupdrvTableInitClass(ic);

  return ic;
}

Ihandle* IupTable(void)
{
  return IupCreate("table");
}
