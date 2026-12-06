/** \file
 * \brief Popover Control
 *
 * See Copyright Notice in "iup.h"
 */

#include <stdio.h>
#include <string.h>

#include "iup.h"
#include "iupcbs.h"

#include "iup_object.h"
#include "iup_layout.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_class.h"
#include "iup_drvinfo.h"
#include "iup_popover.h"

#include "iupefl_drv.h"


static Eo* eflPopoverGetAnchorGeometry(Ihandle* ih, Eina_Rect* geom)
{
  Ihandle* anchor = (Ihandle*)iupAttribGet(ih, "_IUP_POPOVER_ANCHOR");
  int ax, ay, aw, ah;
  Eo* widget = (Eo*)iupPopoverGetAnchorHandle(ih, &ax, &ay, &aw, &ah);
  if (!widget)
    return NULL;

  if (widget == (Eo*)anchor->handle)
  {
    widget = iupeflGetWidget(anchor);
    if (!widget)
      return NULL;
    *geom = efl_gfx_entity_geometry_get(widget);
    if (iupAttribGet(ih, "ANCHORRECT"))
    {
      geom->x += ax;
      geom->y += ay;
      geom->w = aw;
      geom->h = ah;
    }
  }
  else
  {
    *geom = efl_gfx_entity_geometry_get(widget);
    geom->x += ax;
    geom->y += ay;
    geom->w = aw;
    geom->h = ah;
  }
  return widget;
}

static Eina_Bool eflPopoverIsCursorOverAnchor(Ihandle* ih)
{
  Eo* anchor_widget;
  Eo* anchor_win;
  Eina_Rect anchor_geom;
  int cursor_x, cursor_y;
  int win_x = 0, win_y = 0;

  anchor_widget = eflPopoverGetAnchorGeometry(ih, &anchor_geom);
  if (!anchor_widget)
    return EINA_FALSE;

  iupdrvGetCursorPos(&cursor_x, &cursor_y);
  iupdrvAddScreenOffset(&cursor_x, &cursor_y, 1);

  anchor_win = efl_provider_find(anchor_widget, EFL_UI_WIN_CLASS);
  if (anchor_win)
    elm_win_screen_position_get(anchor_win, &win_x, &win_y);

  anchor_geom.x += win_x;
  anchor_geom.y += win_y;

  if (cursor_x >= anchor_geom.x && cursor_x < anchor_geom.x + anchor_geom.w &&
      cursor_y >= anchor_geom.y && cursor_y < anchor_geom.y + anchor_geom.h)
    return EINA_TRUE;

  return EINA_FALSE;
}

static void eflPopoverHide(Ihandle* ih)
{
  Eo* popup_win = iupeflGetWidget(ih);
  IFni show_cb;

  if (!popup_win || !iupeflIsVisible(popup_win))
    return;

  efl_gfx_entity_visible_set(popup_win, EINA_FALSE);

  show_cb = (IFni)IupGetCallback(ih, "SHOW_CB");
  if (show_cb)
    show_cb(ih, IUP_HIDE);
}

static void eflPopoverAutoHide(Ihandle* ih)
{
  if (!iupAttribGetBoolean(ih, "AUTOHIDE"))
    return;

  if (eflPopoverIsCursorOverAnchor(ih))
    return;

  eflPopoverHide(ih);
}

static void eflPopoverKeyDownCb(void* data, const Efl_Event* ev)
{
  Ihandle* ih = (Ihandle*)data;
  const char* keyname = efl_input_key_name_get(ev->info);

  if (!keyname || strcmp(keyname, "Escape") != 0)
    return;

  if (iupAttribGetBoolean(ih, "AUTOHIDE"))
    eflPopoverHide(ih);
}

static void eflPopoverFocusOutCb(void* data, const Efl_Event* ev)
{
  (void)ev;

  eflPopoverAutoHide((Ihandle*)data);
}

static Eina_Bool eflPopoverMouseDownCb(void* data, int type, void* event)
{
  Ihandle* ih = (Ihandle*)data;
  Ecore_Event_Mouse_Button* ev = (Ecore_Event_Mouse_Button*)event;
  Eo* popup_win = iupeflGetWidget(ih);
  Eina_Rect geom;

  (void)type;

  if (!popup_win || !iupeflIsVisible(popup_win))
    return ECORE_CALLBACK_PASS_ON;

  geom = efl_gfx_entity_geometry_get(popup_win);

  if (ev->root.x >= geom.x && ev->root.x < geom.x + geom.w &&
      ev->root.y >= geom.y && ev->root.y < geom.y + geom.h)
    return ECORE_CALLBACK_PASS_ON;

  eflPopoverAutoHide(ih);

  return ECORE_CALLBACK_PASS_ON;
}

static int eflPopoverMapMethod(Ihandle* ih)
{
  Eina_Rect anchor_geom;
  Eo* anchor_widget;
  Eo* parent_win;
  Eo* popup_win;
  Eo* frame;

  anchor_widget = eflPopoverGetAnchorGeometry(ih, &anchor_geom);
  if (!anchor_widget)
    return IUP_ERROR;

  parent_win = efl_provider_find(anchor_widget, EFL_UI_WIN_CLASS);
  if (!parent_win)
    parent_win = iupeflGetMainWindow();
  if (!parent_win)
    return IUP_ERROR;

  popup_win = efl_add(EFL_UI_WIN_CLASS, parent_win, efl_ui_win_type_set(efl_added, EFL_UI_WIN_TYPE_POPUP_MENU));
  if (!popup_win)
    return IUP_ERROR;

  ih->handle = (InativeHandle*)popup_win;

  efl_ui_win_borderless_set(popup_win, EINA_TRUE);
  elm_win_override_set(popup_win, EINA_TRUE);

  frame = efl_add(EFL_UI_FRAME_CLASS, popup_win);
  if (frame)
  {
    efl_text_set(frame, "");
    efl_gfx_hint_weight_set(frame, EFL_GFX_HINT_EXPAND, EFL_GFX_HINT_EXPAND);
    efl_gfx_hint_align_set(frame, -1.0, -1.0);
    efl_gfx_entity_visible_set(frame, EINA_TRUE);
    iupAttribSet(ih, "_IUP_EFL_FRAME", (char*)frame);
    iupAttribSet(ih, "_IUP_EFL_INNER", (char*)frame);
  }
  else
  {
    iupAttribSet(ih, "_IUP_EFL_INNER", (char*)popup_win);
  }

  efl_event_callback_add(popup_win, EFL_EVENT_FOCUS_OUT, eflPopoverFocusOutCb, ih);
  efl_event_callback_add(popup_win, EFL_EVENT_KEY_DOWN, eflPopoverKeyDownCb, ih);
  iupAttribSet(ih, "_IUP_EFL_MOUSEDOWN", (char*)ecore_event_handler_add(ECORE_EVENT_MOUSE_BUTTON_DOWN, eflPopoverMouseDownCb, ih));

  return IUP_NOERROR;
}

static void eflPopoverUnMapMethod(Ihandle* ih)
{
  Eo* popup_win = iupeflGetWidget(ih);
  Ecore_Event_Handler* handler = (Ecore_Event_Handler*)iupAttribGet(ih, "_IUP_EFL_MOUSEDOWN");

  if (handler)
  {
    ecore_event_handler_del(handler);
    iupAttribSet(ih, "_IUP_EFL_MOUSEDOWN", NULL);
  }

  if (popup_win)
  {
    efl_event_callback_del(popup_win, EFL_EVENT_FOCUS_OUT, eflPopoverFocusOutCb, ih);
    efl_event_callback_del(popup_win, EFL_EVENT_KEY_DOWN, eflPopoverKeyDownCb, ih);
    iupeflDelete(popup_win);
  }

  iupAttribSet(ih, "_IUP_EFL_FRAME", NULL);
  iupAttribSet(ih, "_IUP_EFL_INNER", NULL);
  ih->handle = NULL;

}

static void eflPopoverLayoutUpdateMethod(Ihandle* ih)
{
  Eo* popup_win = iupeflGetWidget(ih);
  Eo* frame = (Eo*)iupAttribGet(ih, "_IUP_EFL_FRAME");

  if (!popup_win)
    return;

  if (frame)
    efl_gfx_entity_size_set(frame, EINA_SIZE2D(ih->currentwidth, ih->currentheight));

  if (ih->firstchild)
  {
    Ihandle* child;
    ih->iclass->SetChildrenPosition(ih, 0, 0);

    for (child = ih->firstchild; child; child = child->brother)
      iupLayoutUpdate(child);
  }
}

static void* eflPopoverGetInnerNativeContainerHandleMethod(Ihandle* ih, Ihandle* child)
{
  (void)child;
  return iupAttribGet(ih, "_IUP_EFL_INNER");
}

static int eflPopoverSetVisibleAttrib(Ihandle* ih, const char* value)
{
  if (iupStrBoolean(value))
  {
    Eo* popup_win;
    Ihandle* anchor;
    Eo* anchor_widget;
    Eina_Rect anchor_geom;
    int x, y;

    anchor = (Ihandle*)iupAttribGet(ih, "_IUP_POPOVER_ANCHOR");
    anchor_widget = eflPopoverGetAnchorGeometry(ih, &anchor_geom);
    if (!anchor_widget)
      return 0;

    if (!ih->handle)
    {
      if (IupMap(ih) == IUP_ERROR)
        return 0;
    }

    popup_win = iupeflGetWidget(ih);

    if (ih->firstchild)
      iupLayoutCompute(ih);

    {
      Eo* anchor_win;
      int win_x = 0, win_y = 0;

      anchor_win = efl_provider_find(anchor_widget, EFL_UI_WIN_CLASS);
      if (!anchor_win)
      {
        Ihandle* dlg = IupGetDialog(anchor);
        if (dlg && dlg->handle)
          anchor_win = iupeflGetWidget(dlg);
      }
      if (anchor_win)
        elm_win_screen_position_get(anchor_win, &win_x, &win_y);

      anchor_geom.x += win_x;
      anchor_geom.y += win_y;
    }

    iupPopoverCalcPosition(ih,
      anchor_geom.x, anchor_geom.y, anchor_geom.w, anchor_geom.h,
      ih->currentwidth, ih->currentheight,
      &x, &y);

    efl_gfx_entity_size_set(popup_win, EINA_SIZE2D(ih->currentwidth, ih->currentheight));
    efl_gfx_entity_position_set(popup_win, EINA_POSITION2D(x, y));

    if (ih->firstchild)
      eflPopoverLayoutUpdateMethod(ih);

    efl_gfx_entity_visible_set(popup_win, EINA_TRUE);

    efl_ui_win_activate(popup_win);

    {
      Ecore_Evas* ee = ecore_evas_ecore_evas_get(evas_object_evas_get(popup_win));
      if (ee)
        ecore_evas_focus_set(ee, EINA_TRUE);
    }

    {
      IFni show_cb = (IFni)IupGetCallback(ih, "SHOW_CB");
      if (show_cb)
        show_cb(ih, IUP_SHOW);
    }
  }
  else
  {
    if (ih->handle)
    {
      efl_gfx_entity_visible_set(iupeflGetWidget(ih), EINA_FALSE);

      {
        IFni show_cb = (IFni)IupGetCallback(ih, "SHOW_CB");
        if (show_cb)
          show_cb(ih, IUP_HIDE);
      }
    }
  }

  return 0;
}

static char* eflPopoverGetVisibleAttrib(Ihandle* ih)
{
  Eo* popup_win = iupeflGetWidget(ih);

  if (!popup_win)
    return "NO";

  if (iupeflIsVisible(popup_win))
    return "YES";

  return "NO";
}

IUP_SDK_API void iupdrvPopoverInitClass(Iclass* ic)
{
  ic->Map = eflPopoverMapMethod;
  ic->UnMap = eflPopoverUnMapMethod;
  ic->LayoutUpdate = eflPopoverLayoutUpdateMethod;
  ic->GetInnerNativeContainerHandle = eflPopoverGetInnerNativeContainerHandleMethod;

  iupClassRegisterAttribute(ic, "VISIBLE", eflPopoverGetVisibleAttrib, eflPopoverSetVisibleAttrib, NULL, NULL, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
}
