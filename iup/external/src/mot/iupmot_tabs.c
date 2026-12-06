/** \file
* \brief Tabs Control
*
* See Copyright Notice in "iup.h"
*/

#include <Xm/Xm.h>
#include <Xm/Notebook.h>
#include <Xm/BulletinB.h>
#include <Xm/PushB.h>
#include <Xm/Label.h>
#include <Xm/Form.h>

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <memory.h>

#include "iup.h"
#include "iupcbs.h"

#include "iup_object.h"
#include "iup_layout.h"
#include "iup_childtree.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_dialog.h"
#include "iup_drvfont.h"
#include "iup_tabs.h"
#include "iup_image.h"

#include "iupmot_drv.h"
#include "iupmot_color.h"


#define ITABS_CLOSE_SIZE 12

static Pixmap mot_tabs_close_pixmap = 0;

static void motTabsInitializeClosePixmap(Widget parent)
{
  if (mot_tabs_close_pixmap != 0)
    return;

  static unsigned char close_bits[] = {
    0x00, 0x00,
    0x00, 0x00,
    0x0c, 0x03,
    0x9c, 0x03,
    0xf8, 0x01,
    0xf0, 0x00,
    0xf0, 0x00,
    0xf8, 0x01,
    0x9c, 0x03,
    0x0c, 0x03,
    0x00, 0x00,
    0x00, 0x00
  };

  mot_tabs_close_pixmap = XCreateBitmapFromData(XtDisplay(parent), RootWindowOfScreen(XtScreen(parent)),
                                                (char*)close_bits, ITABS_CLOSE_SIZE, ITABS_CLOSE_SIZE);
}


IUP_SDK_API int iupdrvTabsExtraMargin(void)
{
  return 0;
}

IUP_SDK_API int iupdrvTabsExtraDecor(Ihandle* ih)
{
  (void)ih;
  return 1;
}

IUP_SDK_API int iupdrvTabsGetLineCountAttrib(Ihandle* ih)
{
  (void)ih;
  return 1;
}

static Ihandle* motTabsChildAtPage(Ihandle* ih, int pos)
{
  Ihandle* removed = (Ihandle*)iupAttribGet(ih, "_IUPMOT_REMOVED_CHILD");
  if (removed)
  {
    int removed_pos = iupAttribGetInt(ih, "_IUPMOT_REMOVED_POS");
    if (pos == removed_pos)
      return removed;
    if (pos > removed_pos)
      pos--;
  }
  return IupGetChild(ih, pos);
}

IUP_SDK_API void iupdrvTabsSetCurrentTab(Ihandle* ih, int pos)
{
  Ihandle* child = motTabsChildAtPage(ih, pos);
  Ihandle* curr_child = motTabsChildAtPage(ih, iupdrvTabsGetCurrentTab(ih));
  Widget child_manager = (Widget)iupAttribGet(child, "_IUPTAB_CONTAINER");
  Widget curr_child_manager = (Widget)iupAttribGet(curr_child, "_IUPTAB_CONTAINER");
  XtMapWidget(child_manager);
  if (curr_child_manager) XtUnmapWidget(curr_child_manager);

  XtVaSetValues(ih->handle, XmNcurrentPageNumber, pos, NULL);
}

IUP_SDK_API int iupdrvTabsGetCurrentTab(Ihandle* ih)
{
  int pos;
  XtVaGetValues(ih->handle, XmNcurrentPageNumber, &pos, NULL);
  return pos;
}

IUP_SDK_API void iupdrvTabsGetTabSize(Ihandle* ih, const char* tab_title, const char* tab_image, int* tab_width, int* tab_height)
{
  int width = 0;
  int height = 0;
  int text_width = 0;
  int text_height = 0;

  if (tab_title)
  {
    text_width = iupdrvFontGetStringWidth(ih, tab_title);
    iupdrvFontGetCharSize(ih, NULL, &text_height);
    width = text_width;
    height = text_height;
  }

  if (tab_image)
  {
    void* img = iupImageGetImage(tab_image, ih, 0, NULL);
    if (img)
    {
      int img_w, img_h;
      iupdrvImageGetInfo(img, &img_w, &img_h, NULL);
      width += img_w;
      if (tab_title)
        width += 3;  /* spacing between icon and text */
      if (img_h > height)
        height = img_h;
    }
  }

  if (ih->data->horiz_padding > 0)
    width += 2 * ih->data->horiz_padding;
  else
    width += 30;  /* Matches XmNotebook's actual tab rendering */

  if (ih->data->vert_padding > 0)
    height += 2 * ih->data->vert_padding;
  else
    height += 12;  /* Matches XmNotebook's actual tab rendering */

  if (tab_width) *tab_width = width;
  if (tab_height) *tab_height = height;
}

static void motTabsUpdatePageNumber(Ihandle* ih)
{
  int pos, old_pos;
  Ihandle* child;
  for (pos = 0, child = ih->firstchild; child; child = child->brother, pos++)
  {
    Widget child_manager = (Widget)iupAttribGet(child, "_IUPTAB_CONTAINER");
    if (child_manager)
    {
      old_pos = iupAttribGetInt(child, "_IUPMOT_TABNUMBER");  /* did not work when using XtVaGetValues(child_manager, XmNpageNumber) */
      if (pos != old_pos)
      {
        Widget tab_button = (Widget)iupAttribGet(child, "_IUPMOT_TABBUTTON");
        XWindowAttributes wa;
        XGetWindowAttributes(iupmot_display, XtWindow(tab_button), &wa);
        if (wa.map_state == IsViewable)
        {
          XtVaSetValues(child_manager, XmNpageNumber, pos, NULL);
          XtVaSetValues(tab_button, XmNpageNumber, pos, NULL);
        }
        else
        {
          XtVaSetValues(child_manager, XmNpageNumber, XmUNSPECIFIED_PAGE_NUMBER, NULL);
          XtVaSetValues(tab_button, XmNpageNumber, XmUNSPECIFIED_PAGE_NUMBER, NULL);
        }
        iupAttribSetInt(child, "_IUPMOT_TABNUMBER", pos);
      }
    }
  }
}

static void motTabsUpdatePageBgPixmap(Ihandle* ih, Pixmap pixmap)
{
  Ihandle* child;
  for (child = ih->firstchild; child; child = child->brother)
  {
    Widget child_manager = (Widget)iupAttribGet(child, "_IUPTAB_CONTAINER");
    if (child_manager)
      XtVaSetValues(child_manager, XmNbackgroundPixmap, pixmap, NULL);
  }
}

static void motTabsUpdatePageBgColor(Ihandle* ih, Pixel color)
{
  Ihandle* child;
  for (child = ih->firstchild; child; child = child->brother)
  {
    Widget child_manager = (Widget)iupAttribGet(child, "_IUPTAB_CONTAINER");
    if (child_manager)
      iupmotSetBgColor(child_manager, color);
  }
}

static void motTabsSetTabFgColor(Ihandle* child, Pixel color)
{
  Widget tab_label = (Widget)iupAttribGet(child, "_IUPMOT_TABLABEL");
  Widget tab_button = (Widget)iupAttribGet(child, "_IUPMOT_TABBUTTON");
  Widget tab_close = (Widget)iupAttribGet(child, "_IUPMOT_TABCLOSE");
  Pixel tab_color = iupmotColorGetPixelStr(iupAttribGet(child, "TABFORECOLOR"));
  if (tab_color != (Pixel)-1)
    color = tab_color;

  if (tab_label)
    XtVaSetValues(tab_label, XmNforeground, color, NULL);
  if (tab_button)
    XtVaSetValues(tab_button, XmNforeground, color, NULL);
  if (tab_close)
    XtVaSetValues(tab_close, XmNforeground, color, NULL);
}

static void motTabsUpdateButtonsFgColor(Ihandle* ih, Pixel color)
{
  Ihandle* child;
  for (child = ih->firstchild; child; child = child->brother)
    motTabsSetTabFgColor(child, color);
}

static void motTabsSetTabBgColor(Ihandle* child, Pixel color)
{
  Widget tab_label = (Widget)iupAttribGet(child, "_IUPMOT_TABLABEL");
  Widget tab_button = (Widget)iupAttribGet(child, "_IUPMOT_TABBUTTON");
  Widget tab_close = (Widget)iupAttribGet(child, "_IUPMOT_TABCLOSE");

  if (tab_label)
    iupmotSetBgColor(tab_label, color);
  if (tab_button)
    iupmotSetBgColor(tab_button, color);
  if (tab_close)
    iupmotSetBgColor(tab_close, color);
}

static void motTabsUpdateButtonsBgColor(Ihandle* ih, Pixel color)
{
  Ihandle* child;
  for (child = ih->firstchild; child; child = child->brother)
    motTabsSetTabBgColor(child, color);
}

static void motTabsUpdateTabSize(Widget tab_button)
{
  int focused, hidden = 0;

  if (!tab_button || !XtIsManaged(tab_button))
    return;

  if (XtIsRealized(tab_button))
  {
    XWindowAttributes wa;
    XGetWindowAttributes(iupmot_display, XtWindow(tab_button), &wa);
    hidden = (wa.map_state == IsUnmapped);
  }

  focused = (XmGetFocusWidget(tab_button) == tab_button);
  XtUnmanageChild(tab_button);
  XtManageChild(tab_button);
  if (hidden)
    XtUnmapWidget(tab_button);
  if (focused)
    XmProcessTraversal(tab_button, XmTRAVERSE_CURRENT);
}

static void motTabsUpdateButtonsPadding(Ihandle* ih)
{
  Ihandle* child;
  for (child = ih->firstchild; child; child = child->brother)
  {
    Widget tab_label = (Widget)iupAttribGet(child, "_IUPMOT_TABLABEL");
    Widget tab_button = (Widget)iupAttribGet(child, "_IUPMOT_TABBUTTON");
    Widget target = tab_label ? tab_label : tab_button;

    if (target)
    {
      XtVaSetValues(target, XmNmarginHeight, ih->data->vert_padding,
                            XmNmarginWidth, ih->data->horiz_padding, NULL);
      motTabsUpdateTabSize(tab_button);
    }
  }
}

static void motTabsSetTabFont(Ihandle* child, XmFontList fontlist)
{
  Widget tab_label = (Widget)iupAttribGet(child, "_IUPMOT_TABLABEL");
  Widget tab_button = (Widget)iupAttribGet(child, "_IUPMOT_TABBUTTON");
  Widget target = tab_label ? tab_label : tab_button;

  if (target)
    XtVaSetValues(target, XmNrenderTable, fontlist, NULL);
}

static void motTabsUpdatePageFont(Ihandle* ih)
{
  Ihandle* child;
  XmFontList fontlist = (XmFontList)iupmotGetFontListAttrib(ih);

  for (child = ih->firstchild; child; child = child->brother)
  {
    motTabsSetTabFont(child, fontlist);
    motTabsUpdateTabSize((Widget)iupAttribGet(child, "_IUPMOT_TABBUTTON"));
  }
}

/* ------------------------------------------------------------------------- */
/* motTabs - Sets and Gets accessors                                         */
/* ------------------------------------------------------------------------- */

static int motTabsSetTabPaddingAttrib(Ihandle* ih, const char* value)
{
  iupStrToIntInt(value, &ih->data->horiz_padding, &ih->data->vert_padding, 'x');

  if (ih->handle)
    motTabsUpdateButtonsPadding(ih);
  return 0;
}

static void motTabsUpdateTabType(Ihandle* ih)
{
  if (ih->data->type == ITABS_LEFT)
    XtVaSetValues(ih->handle, XmNbackPagePlacement, XmBOTTOM_LEFT,
                              XmNorientation, XmHORIZONTAL,
                              NULL);
  else if(ih->data->type == ITABS_RIGHT)
    XtVaSetValues(ih->handle, XmNbackPagePlacement, XmBOTTOM_RIGHT,
                              XmNorientation, XmHORIZONTAL,
                              NULL);
  else if(ih->data->type == ITABS_BOTTOM)
    XtVaSetValues(ih->handle, XmNbackPagePlacement, XmBOTTOM_RIGHT,
                              XmNorientation, XmVERTICAL,
                              NULL);
  else /* "TOP" */
    XtVaSetValues(ih->handle, XmNbackPagePlacement, XmTOP_RIGHT,
                              XmNorientation, XmVERTICAL,
                              NULL);
}

static int motTabsSetTabTypeAttrib(Ihandle* ih, const char* value)
{
  if (iupStrEqualNoCase(value, "LEFT"))
    ih->data->type = ITABS_LEFT;
  else if(iupStrEqualNoCase(value, "RIGHT"))
    ih->data->type = ITABS_RIGHT;
  else if(iupStrEqualNoCase(value, "BOTTOM"))
    ih->data->type = ITABS_BOTTOM;
  else /* "TOP" */
    ih->data->type = ITABS_TOP;

  if (ih->handle)
    motTabsUpdateTabType(ih);  /* for this to work must be updated in map */

  return 0;
}

static int motTabsSetBgColorAttrib(Ihandle* ih, const char* value)
{
  Pixel color;

  /* given value is used only for child, to the Tabs must use only from parent */
  char* parent_value = iupBaseNativeParentGetBgColor(ih);

  color = iupmotColorGetPixelStr(parent_value);
  if (color != (Pixel)-1)
  {
    iupmotSetBgColor(ih->handle, color);
    motTabsUpdatePageBgColor(ih, color);
  }

  color = iupmotColorGetPixelStr(value);
  if (color != (Pixel)-1)
    motTabsUpdateButtonsBgColor(ih, color);

  return 1;
}

static int motTabsSetBackgroundAttrib(Ihandle* ih, const char* value)
{
  /* given value is used only for child, to the Tabs must use only from parent */
  char* parent_value = iupAttribGetInheritNativeParent(ih, "BACKGROUND");

  Pixel color = iupmotColorGetPixelStr(parent_value);
  if (color != (Pixel)-1)
  {
    iupmotSetBgColor(ih->handle, color);
    motTabsUpdatePageBgColor(ih, color);
  }
  else
  {
    Pixmap pixmap = (Pixmap)iupImageGetImage(parent_value, ih, 0, NULL);
    if (pixmap)
    {
      XtVaSetValues(ih->handle, XmNbackgroundPixmap, pixmap, NULL);
      motTabsUpdatePageBgPixmap(ih, pixmap);
    }
  }

  (void)value;
  return 1;
}

static int motTabsSetFgColorAttrib(Ihandle* ih, const char* value)
{
  Pixel color = iupmotColorGetPixelStr(value);
  if (color != (Pixel)-1)
  {
    XtVaSetValues(ih->handle, XmNforeground, color, NULL);
    motTabsUpdateButtonsFgColor(ih, color);
    return 1;
  }
  return 0;
}

static int motTabsSetFontAttrib(Ihandle* ih, const char* value)
{
  if (!iupdrvSetFontAttrib(ih, value))
    return 0;
  if (ih->handle)
    motTabsUpdatePageFont(ih);
  return 1;
}

static int motTabsSetTabTitleAttrib(Ihandle* ih, int pos, const char* value)
{
  Ihandle* child = IupGetChild(ih, pos);
  if (child)
    iupAttribSetStr(child, "TABTITLE", value);

  if (value)
  {
    Widget tab_label = (Widget)iupAttribGet(child, "_IUPMOT_TABLABEL");
    Widget tab_button = (Widget)iupAttribGet(child, "_IUPMOT_TABBUTTON");

    if (tab_label)
      iupmotSetMnemonicTitle(ih, tab_label, pos, value);
    else if (tab_button)
      iupmotSetMnemonicTitle(ih, tab_button, pos, value);
    motTabsUpdateTabSize(tab_button);
  }

  return 0;
}

static int motTabsSetTabImageAttrib(Ihandle* ih, int pos, const char* value)
{
  Widget target;
  Ihandle* child = IupGetChild(ih, pos);
  if (child)
    iupAttribSetStr(child, "TABIMAGE", value);

  Widget tab_label = (Widget)iupAttribGet(child, "_IUPMOT_TABLABEL");
  Widget tab_button = (Widget)iupAttribGet(child, "_IUPMOT_TABBUTTON");
  target = tab_label ? tab_label : tab_button;

  if (target)
  {
    if (value)
    {
      Pixmap pixmap = (Pixmap)iupImageGetImage(value, ih, 0, NULL);
      if (pixmap)
        XtVaSetValues(target, XmNlabelPixmap, pixmap, NULL);
    }
    else
      XtVaSetValues(target, XmNlabelPixmap, NULL, NULL);
    motTabsUpdateTabSize(tab_button);
  }
  return 1;
}

static int motTabsSetTabVisibleAttrib(Ihandle* ih, int pos, const char* value)
{
  Ihandle* child = IupGetChild(ih, pos);
  Widget tab_button = (Widget)iupAttribGet(child, "_IUPMOT_TABBUTTON");
  Widget child_manager = (Widget)iupAttribGet(child, "_IUPTAB_CONTAINER");
  if (iupStrBoolean(value))
  {
    XtVaSetValues(child_manager, XmNpageNumber, pos, NULL);
    XtVaSetValues(tab_button, XmNpageNumber, pos, NULL);

    XtMapWidget(tab_button);
    XtMapWidget(child_manager);
  }
  else
  {
    iupTabsCheckCurrentTab(ih, pos, 0);

    XtVaSetValues(child_manager, XmNpageNumber, XmUNSPECIFIED_PAGE_NUMBER, NULL);
    XtVaSetValues(tab_button, XmNpageNumber, XmUNSPECIFIED_PAGE_NUMBER, NULL);

    XtUnmapWidget(tab_button);
    XtUnmapWidget(child_manager);
  }
  return 0;
}

IUP_SDK_API int iupdrvTabsIsTabVisible(Ihandle* child, int pos)
{
  Widget tab_button = (Widget)iupAttribGet(child, "_IUPMOT_TABBUTTON");
  XWindowAttributes wa;
  XGetWindowAttributes(iupmot_display, XtWindow(tab_button), &wa);
  (void)pos;
  return (wa.map_state == IsViewable);
}


/* ------------------------------------------------------------------------- */
/* motTabs - Callback                                                        */
/* ------------------------------------------------------------------------- */


static void motTabsChangeTimeout(XtPointer client_data, XtIntervalId* id)
{
  Ihandle* ih = (Ihandle*)client_data;
  IFnnn cb = (IFnnn)IupGetCallback(ih, "TABCHANGE_CB");
  int prev_pos = iupAttribGetInt(ih, "_IUPMOT_TABCHANGE_PREV");
  int pos = iupdrvTabsGetCurrentTab(ih);
  (void)id;

  iupAttribSet(ih, "_IUPMOT_TABCHANGE_ID", NULL);

  if (pos == prev_pos)
    return;

  if (cb)
    cb(ih, IupGetChild(ih, pos), IupGetChild(ih, prev_pos));
  else
  {
    IFnii cb2 = (IFnii)IupGetCallback(ih, "TABCHANGEPOS_CB");
    if (cb2)
      cb2(ih, pos, prev_pos);
  }
}

static void motTabsQueueChange(Ihandle* ih, int prev_pos)
{
  if (!IupGetCallback(ih, "TABCHANGE_CB") && !IupGetCallback(ih, "TABCHANGEPOS_CB"))
    return;

  if (iupAttribGet(ih, "_IUPMOT_TABCHANGE_ID"))
    return;

  iupAttribSetInt(ih, "_IUPMOT_TABCHANGE_PREV", prev_pos);
  iupAttribSet(ih, "_IUPMOT_TABCHANGE_ID", (char*)XtAppAddTimeOut(iupmot_appcontext, 0, motTabsChangeTimeout, (XtPointer)ih));
}

static void motTabsPageChangedCallback(Widget w, Ihandle* ih, XmNotebookCallbackStruct* nptr)
{
  if (nptr->reason == XmCR_MAJOR_TAB)
  {
    Ihandle* child = IupGetChild(ih, nptr->page_number);
    Ihandle* prev_child = IupGetChild(ih, nptr->prev_page_number);

    Widget tab_container = (Widget)iupAttribGet(child, "_IUPTAB_CONTAINER");
    Widget prev_tab_container = (Widget)iupAttribGet(prev_child, "_IUPTAB_CONTAINER");

    if (iupAttribGet(ih, "_IUPMOT_IGNORE_PAGECHANGE"))
      return;

    if (tab_container) XtMapWidget(tab_container);  /* show new page, if any */
    if (prev_tab_container) XtUnmapWidget(prev_tab_container); /* hide previous page, if any */

    motTabsQueueChange(ih, nptr->prev_page_number);
  }
  (void)w;
}

static void motTabsButtonPressEvent(Widget w, Ihandle* child, XButtonEvent* evt, Boolean* cont)
{
  Ihandle* ih = IupGetParent(child);
  int pos = iupAttribGetInt(child, "_IUPMOT_TABNUMBER");
  (void)w;
  (void)cont;

  if (evt->type==ButtonPress && evt->button==Button1)
  {
    Widget tab_close = (Widget)iupAttribGet(child, "_IUPMOT_TABCLOSE");
    if (tab_close)
    {
      Window child_window;
      int x_rel, y_rel;
      XTranslateCoordinates(iupmot_display, evt->window, XtWindow(tab_close),
                            evt->x, evt->y, &x_rel, &y_rel, &child_window);

      Dimension width, height;
      XtVaGetValues(tab_close, XmNwidth, &width, XmNheight, &height, NULL);
      if (child_window == XtWindow(tab_close) ||
          (x_rel >= 0 && x_rel < width && y_rel >= 0 && y_rel < height))
      {
        return;
      }

      {
        int prev_pos = iupdrvTabsGetCurrentTab(ih);
        iupdrvTabsSetCurrentTab(ih, pos);
        if (prev_pos != pos)
          motTabsQueueChange(ih, prev_pos);
      }
    }
  }
  else if (evt->type==ButtonPress && evt->button==Button3)
  {
    IFni cb = (IFni)IupGetCallback(ih, "RIGHTCLICK_CB");
    if (cb)
      cb(ih, pos);
  }
}

static void motTabsCloseButtonActivate(Widget w, XtPointer client_data, XtPointer call_data)
{
  Ihandle* child = (Ihandle*)client_data;
  Ihandle* ih = IupGetParent(child);
  int pos = iupAttribGetInt(child, "_IUPMOT_TABNUMBER");
  IFni cb;
  int ret = IUP_DEFAULT;

  (void)w;
  (void)call_data;

  cb = (IFni)IupGetCallback(ih, "TABCLOSE_CB");
  if (cb)
    ret = cb(ih, pos);

  if (ret == IUP_CONTINUE)
  {
    IupDestroy(child);
    IupRefreshChildren(ih);
  }
  else if (ret == IUP_DEFAULT)
  {
    IupSetAttributeId(ih, "TABVISIBLE", pos, "NO");
  }
}

static void motTabsConfigureNotify(Widget w, XEvent* evt, String* s, Cardinal* card)
{
  /* Motif does not process the changed of position and/or size of children outside the parent's client area.
     Since Notebook pages are not resized until they are moved into the visible area,
     we must update the children position and size when a tab page is resize.
     Since tab pages are not hidden, they are moved outside the visible area,
     a resize occurs every time a tab is activated.
  */
  Ihandle* child;
  (void)s;
  (void)card;
  (void)evt;

  XtVaGetValues(w, XmNuserData, &child, NULL);
  if (!child) return;

  if (child->handle)
    iupLayoutUpdate(child);
}

/* ------------------------------------------------------------------------- */
/* motTabs - Methods and Init Class                                          */
/* ------------------------------------------------------------------------- */

static void motTabsChildAddedMethod(Ihandle* ih, Ihandle* child)
{
  /* make sure it has at least one name */
  if (!iupAttribGetHandleName(child))
    iupAttribSetHandleName(child);

  if (ih->handle)
  {
    Widget child_manager;
    Widget tab_button;
    int num_args = 0, pos;
    Arg args[30];
    char* tabtitle, *tabimage, *background;
    Pixel color;
    Ihandle* current = NULL;
    Ihandle* c;
    int cur_pos = iupdrvTabsGetCurrentTab(ih), i = 0;

    for (c = ih->firstchild; c; c = c->brother)
    {
      if (c == child)
        continue;
      if (i == cur_pos)
      {
        current = c;
        break;
      }
      i++;
    }

    /* open space for new tab number */
    motTabsUpdatePageNumber(ih);

    pos = IupGetChildPos(ih, child);

    /* Create pages */
    child_manager = XtVaCreateManagedWidget(
                    "child_manager",
                    xmBulletinBoardWidgetClass,
                    ih->handle,
                    /* Core */
                    XmNborderWidth, 0,
                    /* Manager */
                    XmNshadowThickness, 0,
                    XmNnavigationType, XmTAB_GROUP,
                    XmNuserData, child, /* used only in motTabsConfigureNotify  */
                    /* BulletinBoard */
                    XmNmarginWidth, 0,
                    XmNmarginHeight, 0,
                    XmNresizePolicy, XmRESIZE_NONE, /* no automatic resize of children */
                    /* Notebook Constraint */
                    XmNnotebookChildType, XmPAGE,
                    XmNpageNumber, pos,
                    XmNresizable, True,
                    NULL);

    XtOverrideTranslations(child_manager, XtParseTranslationTable("<Configure>: iupTabsConfigure()"));

    tabtitle = iupAttribGet(child, "TABTITLE");
    if (!tabtitle)
    {
      tabtitle = iupAttribGetId(ih, "TABTITLE", pos);
      if (tabtitle)
        iupAttribSetStr(child, "TABTITLE", tabtitle);
    }
    tabimage = iupAttribGet(child, "TABIMAGE");
    if (!tabimage)
    {
      tabimage = iupAttribGetId(ih, "TABIMAGE", pos);
      if (tabimage)
        iupAttribSetStr(child, "TABIMAGE", tabimage);
    }
    if (!tabtitle && !tabimage)
      tabtitle = "     ";

    /* Create tabs */
    if (ih->data->show_close)
    {
      Widget tab_form;
      Widget tab_label_widget;
      Widget close_button;

      num_args = 0;
      iupMOT_SETARG(args, num_args, XmNmarginHeight, 0);
      iupMOT_SETARG(args, num_args, XmNmarginWidth, 0);
      iupMOT_SETARG(args, num_args, XmNborderWidth, 0);
      iupMOT_SETARG(args, num_args, XmNshadowThickness, 0);
      iupMOT_SETARG(args, num_args, XmNnotebookChildType, XmMAJOR_TAB);
      iupMOT_SETARG(args, num_args, XmNpageNumber, pos);
      tab_form = XtCreateManagedWidget("tab_form", xmFormWidgetClass, ih->handle, args, num_args);

      motTabsInitializeClosePixmap(ih->handle);
      close_button = XtVaCreateManagedWidget(
        "close_btn",
        xmPushButtonWidgetClass,
        tab_form,
        XmNlabelType, XmPIXMAP,
        XmNlabelPixmap, mot_tabs_close_pixmap,
        XmNlabelInsensitivePixmap, mot_tabs_close_pixmap,
        XmNmarginHeight, 0,
        XmNmarginWidth, 0,
        XmNwidth, ITABS_CLOSE_SIZE + 6,
        XmNheight, ITABS_CLOSE_SIZE + 6,
        XmNshadowThickness, 1,
        XmNhighlightThickness, 0,
        XmNtraversalOn, False,
        XmNrecomputeSize, False,
        XmNtopAttachment, XmATTACH_FORM,
        XmNbottomAttachment, XmATTACH_FORM,
        XmNrightAttachment, XmATTACH_FORM,
        NULL
      );

      tab_label_widget = XtVaCreateManagedWidget(
        "tab_label",
        xmLabelWidgetClass,
        tab_form,
        XmNlabelType, tabtitle ? XmSTRING : XmPIXMAP,
        XmNmarginHeight, ih->data->vert_padding,
        XmNmarginWidth, ih->data->horiz_padding,
        XmNtopAttachment, XmATTACH_FORM,
        XmNbottomAttachment, XmATTACH_FORM,
        XmNleftAttachment, XmATTACH_FORM,
        XmNrightAttachment, XmATTACH_WIDGET,
        XmNrightWidget, close_button,
        XmNrightOffset, 4,
        NULL
      );

      iupmotDisableDragSource(close_button);
      XtAddCallback(close_button, XmNactivateCallback,
                    (XtCallbackProc)motTabsCloseButtonActivate, (XtPointer)child);

      tab_button = tab_form;

      XtAddEventHandler(tab_form, EnterWindowMask, False, (XtEventHandler)iupmotEnterLeaveWindowEvent, (XtPointer)ih);
      XtAddEventHandler(tab_form, LeaveWindowMask, False, (XtEventHandler)iupmotEnterLeaveWindowEvent, (XtPointer)ih);
      XtAddEventHandler(tab_form, FocusChangeMask, False, (XtEventHandler)iupmotFocusChangeEvent, (XtPointer)ih);
      XtAddEventHandler(tab_form, KeyPressMask,    False, (XtEventHandler)iupmotKeyPressEvent, (XtPointer)ih);
      XtAddEventHandler(tab_form, ButtonPressMask, False, (XtEventHandler)motTabsButtonPressEvent, (XtPointer)child);

      XtAddEventHandler(tab_label_widget, ButtonPressMask, False, (XtEventHandler)motTabsButtonPressEvent, (XtPointer)child);

      if (iupStrBoolean(IupGetGlobal("INPUTCALLBACKS")))
      {
        XtAddEventHandler(tab_form, PointerMotionMask, False, (XtEventHandler)iupmotDummyPointerMotionEvent, NULL);
        XtAddEventHandler(child_manager, PointerMotionMask, False, (XtEventHandler)iupmotDummyPointerMotionEvent, NULL);
      }

      if (tabtitle)
        iupmotSetMnemonicTitle(ih, tab_label_widget, pos, tabtitle);
      else
      {
        Pixmap pixmap = (Pixmap)iupImageGetImage(tabimage, ih, 0, NULL);
        if (pixmap)
          XtVaSetValues(tab_label_widget, XmNlabelPixmap, pixmap, NULL);
      }

      iupAttribSet(child, "_IUPMOT_TABLABEL", (char*)tab_label_widget);
      iupAttribSet(child, "_IUPMOT_TABCLOSE", (char*)close_button);
    }
    else
    {
      num_args = 0;
      iupMOT_SETARG(args, num_args, XmNlabelType, tabtitle? XmSTRING: XmPIXMAP);
      iupMOT_SETARG(args, num_args, XmNmarginHeight, ih->data->vert_padding);
      iupMOT_SETARG(args, num_args, XmNmarginWidth, ih->data->horiz_padding);
      iupMOT_SETARG(args, num_args, XmNnotebookChildType, XmMAJOR_TAB);
      iupMOT_SETARG(args, num_args, XmNpageNumber, pos);
      tab_button = XtCreateManagedWidget("tab_button", xmPushButtonWidgetClass, ih->handle, args, num_args);

      iupmotDisableDragSource(tab_button);

      XtAddEventHandler(tab_button, EnterWindowMask, False, (XtEventHandler)iupmotEnterLeaveWindowEvent, (XtPointer)ih);
      XtAddEventHandler(tab_button, LeaveWindowMask, False, (XtEventHandler)iupmotEnterLeaveWindowEvent, (XtPointer)ih);
      XtAddEventHandler(tab_button, FocusChangeMask, False, (XtEventHandler)iupmotFocusChangeEvent, (XtPointer)ih);
      XtAddEventHandler(tab_button, KeyPressMask,    False, (XtEventHandler)iupmotKeyPressEvent, (XtPointer)ih);
      XtAddEventHandler(tab_button, ButtonPressMask, False, (XtEventHandler)motTabsButtonPressEvent, (XtPointer)child);

      if (iupStrBoolean(IupGetGlobal("INPUTCALLBACKS")))
      {
        XtAddEventHandler(tab_button, PointerMotionMask, False, (XtEventHandler)iupmotDummyPointerMotionEvent, NULL);
        XtAddEventHandler(child_manager, PointerMotionMask, False, (XtEventHandler)iupmotDummyPointerMotionEvent, NULL);
      }

      if (tabtitle)
        iupmotSetMnemonicTitle(ih, tab_button, pos, tabtitle);
      else
      {
        Pixmap pixmap = (Pixmap)iupImageGetImage(tabimage, ih, 0, NULL);
        if (pixmap)
          XtVaSetValues(tab_button, XmNlabelPixmap, pixmap, NULL);
      }
    }

    background = iupBaseNativeParentGetBgColorAttrib(ih);
    color = iupmotColorGetPixelStr(background);
    if (color != -1)
      iupmotSetBgColor(child_manager, color);
    else
    {
      Pixmap pixmap = (Pixmap)iupImageGetImage(background, ih, 0, NULL);
      if (pixmap)
      {
        XtVaSetValues(child_manager, XmNbackgroundPixmap, pixmap, NULL);
      }
    }

    iupAttribSet(child, "_IUPTAB_CONTAINER", (char*)child_manager);
    iupAttribSet(child, "_IUPMOT_TABBUTTON", (char*)tab_button);
    iupAttribSetInt(child, "_IUPMOT_TABNUMBER", pos);

    color = iupmotColorGetPixelStr(iupAttribGetStr(ih, "BGCOLOR"));
    if (color != (Pixel)-1)
      motTabsSetTabBgColor(child, color);

    iupTabsGetTabForeColor(ih, child, pos);
    color = iupmotColorGetPixelStr(IupGetAttribute(ih, "FGCOLOR"));
    if (color != (Pixel)-1)
      motTabsSetTabFgColor(child, color);

    motTabsSetTabFont(child, (XmFontList)iupmotGetFontListAttrib(ih));

    XtRealizeWidget(child_manager);
    XtRealizeWidget(tab_button);

    if (current && IupGetChildPos(ih, current) != iupdrvTabsGetCurrentTab(ih))
      XtVaSetValues(ih->handle, XmNcurrentPageNumber, IupGetChildPos(ih, current), NULL);

    if (pos != iupdrvTabsGetCurrentTab(ih))
      XtUnmapWidget(child_manager);
  }
}

static void motTabsChildRemovedMethod(Ihandle* ih, Ihandle* child, int pos)
{
  if (ih->handle)
  {
    Widget child_manager = (Widget)iupAttribGet(child, "_IUPTAB_CONTAINER");
    if (child_manager)
    {
      Widget tab_button = (Widget)iupAttribGet(child, "_IUPMOT_TABBUTTON");
      Ihandle* current;

      if (iupdrvTabsGetCurrentTab(ih) == pos)
        iupAttribSet(ih, "_IUPMOT_IGNORE_PAGECHANGE", "1");

      iupAttribSet(ih, "_IUPMOT_REMOVED_CHILD", (char*)child);
      iupAttribSetInt(ih, "_IUPMOT_REMOVED_POS", pos);
      iupTabsCheckCurrentTab(ih, pos, 1);
      current = motTabsChildAtPage(ih, iupdrvTabsGetCurrentTab(ih));
      iupAttribSet(ih, "_IUPMOT_REMOVED_CHILD", NULL);

      XtDestroyWidget(tab_button);
      XtDestroyWidget(child_manager);

      motTabsUpdatePageNumber(ih);

      if (current && current != child)
        XtVaSetValues(ih->handle, XmNcurrentPageNumber, IupGetChildPos(ih, current), NULL);

      iupAttribSet(child, "_IUPTAB_CONTAINER", NULL);
      iupAttribSet(child, "_IUPMOT_TABBUTTON", NULL);
      iupAttribSet(child, "_IUPMOT_TABLABEL", NULL);
      iupAttribSet(child, "_IUPMOT_TABCLOSE", NULL);
      iupAttribSet(child, "_IUPMOT_TABNUMBER", NULL);

      iupAttribSet(ih, "_IUPMOT_IGNORE_PAGECHANGE", NULL);
    }
  }
}

static int motTabsMapMethod(Ihandle* ih)
{
  int num_args = 0;
  Arg args[30];

  if (!ih->parent)
    return IUP_ERROR;

  /* Core */
  iupMOT_SETARG(args, num_args, XmNmappedWhenManaged, False);  /* not visible when managed */
  iupMOT_SETARG(args, num_args, XmNx, 0);  /* x-position */
  iupMOT_SETARG(args, num_args, XmNy, 0);  /* y-position */
  iupMOT_SETARG(args, num_args, XmNwidth, 10);  /* default width to avoid 0 */
  iupMOT_SETARG(args, num_args, XmNheight, 10); /* default height to avoid 0 */
  /* Manager */
  iupMOT_SETARG(args, num_args, XmNshadowThickness, 0);
  iupMOT_SETARG(args, num_args, XmNtraversalOn, True);
  iupMOT_SETARG(args, num_args, XmNhighlightThickness, 0);
  /* Notebook */
  iupMOT_SETARG(args, num_args, XmNbindingType, XmNONE);
  iupMOT_SETARG(args, num_args, XmNbindingWidth, 0);
  iupMOT_SETARG(args, num_args, XmNfirstPageNumber, 0);  /* IupTabs index always starts with zero */
  iupMOT_SETARG(args, num_args, XmNbackPageSize, 0);
  iupMOT_SETARG(args, num_args, XmNbackPageNumber, 1);
  iupMOT_SETARG(args, num_args, XmNframeShadowThickness, 2);

  ih->handle = XtCreateManagedWidget(
    iupDialogGetChildIdStr(ih),  /* child identifier */
    xmNotebookWidgetClass,       /* widget class */
    iupChildTreeGetNativeParentHandle(ih), /* widget parent */
    args, num_args);

  if (!ih->handle)
    return IUP_ERROR;

  ih->serial = iupDialogGetChildId(ih); /* must be after using the string */

  /* Disable page scroller */
  {
    Widget scroller;
    scroller = XtNameToWidget(ih->handle, "*PageScroller");
    XtUnmanageChild(scroller);
  }

  /* Callbacks */
  XtAddCallback(ih->handle, XmNpageChangedCallback, (XtCallbackProc)motTabsPageChangedCallback, (XtPointer)ih);
  XtAddCallback(ih->handle, XmNhelpCallback, (XtCallbackProc)iupmotHelpCallback, (XtPointer)ih);

  /* update Tab position */
  motTabsUpdateTabType(ih);

  /* initialize the widget */
  XtRealizeWidget(ih->handle);

  /* Create pages and tabs */
  if (ih->firstchild)
  {
    Ihandle* child;
    Ihandle* current_child = (Ihandle*)iupAttribGet(ih, "_IUPTABS_VALUE_HANDLE");

    for (child = ih->firstchild; child; child = child->brother)
      motTabsChildAddedMethod(ih, child);

    if (current_child)
    {
      IupSetAttribute(ih, "VALUE_HANDLE", (char*)current_child);

      /* current value is now given by the native system */
      iupAttribSet(ih, "_IUPTABS_VALUE_HANDLE", NULL);
    }
  }

  return IUP_NOERROR;
}

static int motTabsSetShowCloseAttrib(Ihandle* ih, int pos, const char* value)
{
  if (pos == IUP_INVALID_ID)
  {
    ih->data->show_close = iupStrBoolean(value);

    if (ih->handle)
    {
      int i, count = IupGetChildCount(ih);
      for (i = 0; i < count; i++)
      {
        Ihandle* child = IupGetChild(ih, i);
        if (!child) continue;

        char* child_show_close = iupAttribGet(child, "SHOWCLOSE");
        if (!child_show_close)
          motTabsSetShowCloseAttrib(ih, i, value);
      }
    }

    return 1;
  }
  else
  {
    Ihandle* child = IupGetChild(ih, pos);
    if (child)
      iupAttribSetStr(child, "SHOWCLOSE", value);

    if (ih->handle && child)
    {
      Widget close_button = (Widget)iupAttribGet(child, "_IUPMOT_TABCLOSE");
      if (close_button)
      {
        if (iupStrBoolean(value))
          XtManageChild(close_button);
        else
          XtUnmanageChild(close_button);
      }
    }

    return 0;
  }
}

IUP_SDK_API void iupdrvTabsSetTabForeColor(Ihandle* ih, int pos, const char* color)
{
  Ihandle* child = IupGetChild(ih, pos);
  Pixel fgcolor = iupmotColorGetPixelStr(IupGetAttribute(ih, "FGCOLOR"));
  (void)color;
  if (child && fgcolor != (Pixel)-1)
    motTabsSetTabFgColor(child, fgcolor);
}

static void motTabsUnMapMethod(Ihandle* ih)
{
  XtIntervalId change_id = (XtIntervalId)iupAttribGet(ih, "_IUPMOT_TABCHANGE_ID");
  if (change_id)
  {
    XtRemoveTimeOut(change_id);
    iupAttribSet(ih, "_IUPMOT_TABCHANGE_ID", NULL);
  }

  iupdrvBaseUnMapMethod(ih);
}

IUP_SDK_API void iupdrvTabsInitClass(Iclass* ic)
{
  /* Driver Dependent Class functions */
  ic->Map = motTabsMapMethod;
  ic->UnMap = motTabsUnMapMethod;
  ic->ChildAdded     = motTabsChildAddedMethod;
  ic->ChildRemoved   = motTabsChildRemovedMethod;

  {
    /* Set up a translation table that captures "Resize" events
       (also called ConfigureNotify or Configure events). */
    XtActionsRec rec = {"iupTabsConfigure", motTabsConfigureNotify};
    XtAppAddActions(iupmot_appcontext, &rec, 1);
  }

  iupClassRegisterCallback(ic, "TABCLOSE_CB", "i");

  /* Driver Dependent Attribute functions */

  /* Common */
  iupClassRegisterAttribute(ic, "FONT", NULL, motTabsSetFontAttrib, IUPAF_SAMEASSYSTEM, "DEFAULTFONT", IUPAF_NOT_MAPPED);  /* inherited */

  /* Visual */
  iupClassRegisterAttribute(ic, "BGCOLOR", NULL, motTabsSetBgColorAttrib, IUPAF_SAMEASSYSTEM, "DLGBGCOLOR", IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "FGCOLOR", NULL, motTabsSetFgColorAttrib, IUPAF_SAMEASSYSTEM, "DLGFGCOLOR", IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "BACKGROUND", NULL, motTabsSetBackgroundAttrib, IUPAF_SAMEASSYSTEM, "DLGBGCOLOR", IUPAF_DEFAULT);

  /* IupTabs only */
  iupClassRegisterAttribute(ic, "TABTYPE", iupTabsGetTabTypeAttrib, motTabsSetTabTypeAttrib, IUPAF_SAMEASSYSTEM, "TOP", IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TABORIENTATION", iupTabsGetTabOrientationAttrib, NULL, IUPAF_SAMEASSYSTEM, "HORIZONTAL", IUPAF_READONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);  /* can not be set, always HORIZONTAL in Motif */
  iupClassRegisterAttribute(ic, "TABPADDING", iupTabsGetTabPaddingAttrib, motTabsSetTabPaddingAttrib, IUPAF_SAMEASSYSTEM, "0x0", IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);

  iupClassRegisterAttributeId(ic, "TABTIP", NULL, NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "TABTITLE", iupTabsGetTitleAttrib, motTabsSetTabTitleAttrib, IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "TABIMAGE", NULL, motTabsSetTabImageAttrib, IUPAF_IHANDLENAME|IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "TABVISIBLE", iupTabsGetTabVisibleAttrib, motTabsSetTabVisibleAttrib, IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "SHOWCLOSE", NULL, motTabsSetShowCloseAttrib, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);

  /* NOT supported */
  iupClassRegisterAttribute(ic, "MULTILINE", NULL, NULL, NULL, NULL, IUPAF_NOT_SUPPORTED);
}
