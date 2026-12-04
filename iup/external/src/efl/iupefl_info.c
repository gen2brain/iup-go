/** \file
 * \brief EFL System Information
 *
 * See Copyright Notice in "iup.h"
 */

#include <stdio.h>
#include <stdlib.h>

#include "iup_export.h"
#include "iup_drvinfo.h"
#include "iup_object.h"

#include "iupefl_drv.h"

#ifdef HAVE_ECORE_X
#include <Ecore_X.h>
#endif


static int eflGetWorkArea(int* x, int* y, int* width, int* height)
{
#ifdef HAVE_ECORE_X
  if (!iupeflIsWayland())
  {
    unsigned int desks = 0;
    unsigned int* areas = ecore_x_netwm_desk_workareas_get(ecore_x_window_root_first_get(), &desks);
    if (areas && desks > 0)
    {
      if (x) *x = (int)areas[0];
      if (y) *y = (int)areas[1];
      if (width) *width = (int)areas[2];
      if (height) *height = (int)areas[3];
      free(areas);
      return 1;
    }
    free(areas);
  }
#endif
  (void)x;
  (void)y;
  (void)width;
  (void)height;
  return 0;
}

IUP_SDK_API void iupdrvAddScreenOffset(int* x, int* y, int add)
{
  int dx, dy;

  if (add == 0 || !eflGetWorkArea(&dx, &dy, NULL, NULL))
    return;

  if (add < 0)
  {
    dx = -dx;
    dy = -dy;
  }

  if (x) *x += dx;
  if (y) *y += dy;
}

IUP_SDK_API void iupdrvGetScreenSize(int* width, int* height)
{
  Ecore_Evas* ee;

  if (eflGetWorkArea(NULL, NULL, width, height))
    return;

  ee = ecore_evas_new(NULL, 0, 0, 1, 1, NULL);
  if (ee)
  {
    ecore_evas_screen_geometry_get(ee, NULL, NULL, width, height);
    ecore_evas_free(ee);
  }
  else
  {
    *width = 1920;
    *height = 1080;
  }
}

IUP_SDK_API void iupdrvGetFullSize(int* width, int* height)
{
  iupdrvGetScreenSize(width, height);
}

IUP_SDK_API int iupdrvGetScreenDepth(void)
{
  return 32;
}

IUP_SDK_API double iupdrvGetScreenDpi(void)
{
  Ecore_Evas* ee = ecore_evas_new(NULL, 0, 0, 1, 1, NULL);
  if (ee)
  {
    int dpi_x, dpi_y;
    ecore_evas_screen_dpi_get(ee, &dpi_x, &dpi_y);
    ecore_evas_free(ee);
    return (double)dpi_x;
  }
  return 96.0;
}

IUP_SDK_API double iupdrvGetScreenScale(void)
{
  double scale = elm_config_scale_get();
  return scale > 0 ? scale : 1.0;
}

IUP_SDK_API double iupdrvGetDevicePixelRatio(void)
{
  return 1.0;
}

IUP_SDK_API void iupdrvGetCursorPos(int* x, int* y)
{
  Eo* win = iupeflGetMainWindow();

  *x = 0;
  *y = 0;

  if (iupeflIsWayland())
  {
    Eina_List* list = ecore_evas_ecore_evas_list_get();
    Eina_List* l;
    Ecore_Evas* ee;
    EINA_LIST_FOREACH(list, l, ee)
    {
      Evas* evas = ecore_evas_get(ee);
      if (evas && evas_pointer_inside_get(evas))
      {
        evas_pointer_canvas_xy_get(evas, x, y);
        break;
      }
    }
    eina_list_free(list);
    return;
  }

  if (win)
  {
    Evas* evas = evas_object_evas_get(win);
    if (evas)
    {
      Ecore_Evas* ee = ecore_evas_ecore_evas_get(evas);
      if (ee)
      {
        int wx, wy;
        ecore_evas_geometry_get(ee, &wx, &wy, NULL, NULL);
        ecore_evas_pointer_xy_get(ee, x, y);
        *x += wx;
        *y += wy;
      }
    }
  }

  iupdrvAddScreenOffset(x, y, -1);
}

IUP_SDK_API void iupdrvGetLockKeyState(char* key)
{
  Ihandle* focus = IupGetFocus();
  Ihandle* dlg = focus ? IupGetDialog(focus) : NULL;
  Eo* win = (dlg && dlg->handle) ? iupeflGetWidget(dlg) : iupeflGetMainWindow();
  Evas* evas = win ? evas_object_evas_get(win) : NULL;
  const Evas_Lock* locks = evas ? evas_key_lock_get(evas) : NULL;
  key[0] = (locks && evas_key_lock_is_set(locks, "Caps_Lock")) ? 'C' : ' ';
  key[1] = (locks && evas_key_lock_is_set(locks, "Num_Lock")) ? 'N' : ' ';
  key[2] = (locks && evas_key_lock_is_set(locks, "Scroll_Lock")) ? 'S' : ' ';
  key[3] = 0;
}

IUP_SDK_API void iupdrvGetKeyState(char* key)
{
  Eo* win;

  key[0] = ' ';
  key[1] = ' ';
  key[2] = ' ';
  key[3] = ' ';
  key[4] = 0;

  win = iupeflGetMainWindow();
  if (!win)
    return;

  if (efl_input_modifier_enabled_get(win, EFL_INPUT_MODIFIER_SHIFT, NULL))
    key[0] = 'S';
  if (efl_input_modifier_enabled_get(win, EFL_INPUT_MODIFIER_CONTROL, NULL))
    key[1] = 'C';
  if (efl_input_modifier_enabled_get(win, EFL_INPUT_MODIFIER_ALT, NULL))
    key[2] = 'A';
  if (efl_input_modifier_enabled_get(win, EFL_INPUT_MODIFIER_META, NULL) ||
      efl_input_modifier_enabled_get(win, EFL_INPUT_MODIFIER_SUPER, NULL))
    key[3] = 'Y';
}

IUP_SDK_API void* iupdrvGetDisplay(void)
{
  return NULL;
}

IUP_SDK_API int iupdrvGetScrollbarSize(void)
{
  static int cached_size = 0;
  Eo* win;
  Evas* evas;
  Evas_Object* scroller;

  if (cached_size > 0)
    return cached_size;

  win = iupeflGetMainWindow();
  if (!win)
  {
    cached_size = 15;
    return cached_size;
  }

  evas = evas_object_evas_get(win);
  scroller = elm_scroller_add(win);
  if (scroller)
  {
    Evas_Object* content;
    int sw = 0, cw = 0, ch = 0;

    content = efl_add(EFL_CANVAS_RECTANGLE_CLASS, evas);
    efl_gfx_entity_size_set(content, EINA_SIZE2D(500, 500));
    elm_object_content_set(scroller, content);
    elm_scroller_policy_set(scroller, ELM_SCROLLER_POLICY_ON, ELM_SCROLLER_POLICY_ON);
    efl_gfx_entity_size_set(scroller, EINA_SIZE2D(200, 200));
    efl_gfx_entity_visible_set(scroller, EINA_TRUE);
    evas_smart_objects_calculate(evas);

    Eina_Rect scroller_geom = efl_gfx_entity_geometry_get(scroller);
    sw = scroller_geom.w;
    elm_scroller_region_get(scroller, NULL, NULL, &cw, &ch);

    cached_size = sw - cw;
    if (cached_size <= 0)
      cached_size = 15;

    efl_del(scroller);
  }
  else
    cached_size = 15;

  return cached_size;
}
