/** \file
 * \brief IupTable control internal definitions
 *
 * See Copyright Notice in "iup.h"
 */

#ifndef __IUP_TABLE_H
#define __IUP_TABLE_H

#ifdef __cplusplus
extern "C" {
#endif

/** \defgroup drvtable Driver Table Interface
 * \ingroup drv */


/* ========================================================================= */
/* IupTable Data Structure                                                   */
/* ========================================================================= */

struct _IcontrolData
{
  int num_lin;
  int num_col;

  int sortable;
  int allow_reorder;
  int user_resize;
  int stretch_last;

  int show_image;     /* set before map only */
  int fit_image;      /* default 1 */
  int show_dragdrop;  /* set before map only */

  int cells_lin1, cells_col1;  /* the CELLS range, 0 = only the focus cell */
  int cells_lin2, cells_col2;
  int cells_last[4];           /* range last reported to CELLSELECTION_CB */

  int in_data_cb;

  void* native_data;
};

/* ========================================================================= */
/* Validation Functions (used by core and drivers)                          */
/* ========================================================================= */

int iupTableCheckCellPos(Ihandle* ih, int lin, int col);
char* iupTableGetCellValueCb(Ihandle* ih, int lin, int col);
char* iupTableGetCellImageCb(Ihandle* ih, int lin, int col);
int iupTableGetCellColorCb(Ihandle* ih, const char* cb_name, int lin, int col, int* r, int* g, int* b);
char* iupTableGetCellBgColor(Ihandle* ih, int lin, int col);  /* BGCOLOR_CB in VIRTUALMODE, then L:C, 0:C, L:0 */
char* iupTableGetCellFgColor(Ihandle* ih, int lin, int col);

int iupTableCallDragDropCb(Ihandle* ih, int drag_id, int drop_id, int* is_ctrl);
void iupTableCallMultiSelectionCb(Ihandle* ih);

/* SELECTIONMODE=CELLS: the focus cell is the anchor, the driver reports the user's moves */
int iupTableCellsMode(Ihandle* ih);
int iupTableCellsIsSelected(Ihandle* ih, int lin, int col);
void iupTableCellsGetRange(Ihandle* ih, int* lin1, int* col1, int* lin2, int* col2);
void iupTableCellsCollapse(Ihandle* ih);                     /* the focus cell moved */
int iupTableRightClickKeepsSelection(Ihandle* ih, int lin);
void iupTableRightClickBegin(Ihandle* ih, int lin);
void iupTableRightClickEnd(Ihandle* ih);
void iupTableCellsExtendTo(Ihandle* ih, int lin, int col);   /* drag or shift+click */
void iupTableCellsExtendBy(Ihandle* ih, int dlin, int dcol); /* shift+arrows */
void iupTableCellsSelectAll(Ihandle* ih);
char* iupTableCellsBgColor(void);
char* iupTableCellsFgColor(void);
char* iupTableGetAlternateColor(Ihandle* ih, int lin);
void iupTableMoveLinAttribs(Ihandle* ih, int from_lin, int to_lin);
void iupTableSortLinAttribs(Ihandle* ih, const int* order);
void iupTableMoveColAttribs(Ihandle* ih, int from_col, int to_col);
int iupTableMoveColPos(int col, int from_col, int to_col);
void iupTableNotifyScroll(Ihandle* ih);  /* the visible area scrolled */
void iupTableScrollDone(Ihandle* ih);    /* an asynchronous ORIGIN or SHOW was applied, see _IUPTABLE_SCROLL_PENDING */

/* ========================================================================= */
/* Driver Functions                                                         */
/* ========================================================================= */

/** \addtogroup drvtable
 * @{ */
/* Class initialization */
IUP_SDK_API void iupdrvTableInitClass(Iclass* ic);

/* Table structure */
IUP_SDK_API void iupdrvTableSetNumLin(Ihandle* ih, int num_lin);
IUP_SDK_API void iupdrvTableSetNumCol(Ihandle* ih, int num_col);
IUP_SDK_API void iupdrvTableAddLin(Ihandle* ih, int pos);
IUP_SDK_API void iupdrvTableDelLin(Ihandle* ih, int pos);
IUP_SDK_API void iupdrvTableAddCol(Ihandle* ih, int pos);
IUP_SDK_API void iupdrvTableDelCol(Ihandle* ih, int pos);

/* Cell operations */
IUP_SDK_API void iupdrvTableSetCellValue(Ihandle* ih, int lin, int col, const char* value);
IUP_SDK_API char* iupdrvTableGetCellValue(Ihandle* ih, int lin, int col);
IUP_SDK_API void iupdrvTableSetCellImage(Ihandle* ih, int lin, int col, const char* image);

/* Column operations */
IUP_SDK_API void iupdrvTableSetColTitle(Ihandle* ih, int col, const char* title);
IUP_SDK_API char* iupdrvTableGetColTitle(Ihandle* ih, int col);
IUP_SDK_API void iupdrvTableSetSortSign(Ihandle* ih, int col, int sign);
IUP_SDK_API int iupdrvTableGetSortSign(Ihandle* ih, int col);
IUP_SDK_API void iupdrvTableSetColWidth(Ihandle* ih, int col, int width);
IUP_SDK_API int iupdrvTableGetColWidth(Ihandle* ih, int col);

/* Selection */
IUP_SDK_API void iupdrvTableSetFocusCell(Ihandle* ih, int lin, int col);
IUP_SDK_API void iupdrvTableGetFocusCell(Ihandle* ih, int* lin, int* col);
IUP_SDK_API int iupdrvTableIsLinSelected(Ihandle* ih, int lin);
IUP_SDK_API void iupdrvTableSelectLin(Ihandle* ih, int lin, int select);
IUP_SDK_API int* iupdrvTableGetSelectedLins(Ihandle* ih, int* count);  /* malloc'd, caller frees */

/* Scrolling */
IUP_SDK_API void iupdrvTableScrollToCell(Ihandle* ih, int lin, int col);
IUP_SDK_API void iupdrvTableGetOrigin(Ihandle* ih, int* lin, int* col);
IUP_SDK_API void iupdrvTableSetOrigin(Ihandle* ih, int lin, int col);  /* 0 keeps the current lin or col */

/* Display */
IUP_SDK_API void iupdrvTableRedraw(Ihandle* ih);
IUP_SDK_API void iupdrvTableUpdateCellStyle(Ihandle* ih, int lin, int col);  /* lin 0 = column, col 0 = line, both 0 = table */
IUP_SDK_API void iupdrvTableSetShowGrid(Ihandle* ih, int show);

/* Sizing */
IUP_SDK_API int iupdrvTableGetRowHeight(Ihandle* ih);
IUP_SDK_API int iupdrvTableGetHeaderHeight(Ihandle* ih);
IUP_SDK_API void iupdrvTableAddBorders(Ihandle* ih, int* w, int* h);
/** @} */


#ifdef __cplusplus
}
#endif

#endif
