/** \file
 * \brief ProgressBar Control
 *
 * See Copyright Notice in "iup.h"
 */

#include <stdlib.h>
#include <stdio.h>

#include "iup.h"

#include "iup_object.h"
#include "iup_class.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_progressbar.h"

#include "iupefl_drv.h"


static int eflProgressBarSetValueAttrib(Ihandle* ih, const char* value)
{
  Eo* pbar = iupeflGetWidget(ih);
  double val;

  if (!pbar)
    return 0;

  if (!value)
    ih->data->value = 0;
  else if (iupStrToDouble(value, &val))
    ih->data->value = val;
  else
    return 0;

  iProgressBarCropValue(ih);

  if (ih->data->marquee)
    return 0;

  efl_ui_range_value_set(pbar, ih->data->value);

  return 0;
}

static int eflProgressBarSetMinAttrib(Ihandle* ih, const char* value)
{
  Eo* pbar = iupeflGetWidget(ih);
  double min;

  if (iupStrToDouble(value, &min))
  {
    ih->data->vmin = min;
    iProgressBarCropValue(ih);

    if (pbar)
      efl_ui_range_limits_set(pbar, ih->data->vmin, ih->data->vmax);
  }

  return 0;
}

static int eflProgressBarSetMaxAttrib(Ihandle* ih, const char* value)
{
  Eo* pbar = iupeflGetWidget(ih);
  double max;

  if (iupStrToDouble(value, &max))
  {
    ih->data->vmax = max;
    iProgressBarCropValue(ih);

    if (pbar)
      efl_ui_range_limits_set(pbar, ih->data->vmin, ih->data->vmax);
  }

  return 0;
}

static void eflProgressBarUpdateInfinite(Ihandle* ih, Eo* pbar)
{
  efl_ui_progressbar_infinite_mode_set(pbar, ih->data->marquee && efl_gfx_entity_visible_get(pbar));
}

static void eflProgressBarVisibilityChanged(void* data, const Efl_Event* ev)
{
  eflProgressBarUpdateInfinite((Ihandle*)data, ev->object);
}

static int eflProgressBarSetMarqueeAttrib(Ihandle* ih, const char* value)
{
  Eo* pbar = iupeflGetWidget(ih);

  if (!pbar || iupAttribGet(ih, "_IUPEFL_CIRCULAR"))
    return 0;

  ih->data->marquee = iupStrBoolean(value);
  eflProgressBarUpdateInfinite(ih, pbar);
  if (!ih->data->marquee)
    efl_ui_range_value_set(pbar, ih->data->value);

  return 0;
}

static char* eflProgressBarGetMarqueeAttrib(Ihandle* ih)
{
  return iupStrReturnBoolean(ih->data->marquee);
}

static int eflProgressBarSetOrientationAttrib(Ihandle* ih, const char* value)
{
  Eo* pbar = iupeflGetWidget(ih);

  if (!pbar)
    return 0;

  if (iupStrEqualNoCase(value, "VERTICAL"))
    efl_ui_layout_orientation_set(pbar, EFL_UI_LAYOUT_ORIENTATION_VERTICAL | EFL_UI_LAYOUT_ORIENTATION_INVERTED);
  else
    efl_ui_layout_orientation_set(pbar, EFL_UI_LAYOUT_ORIENTATION_HORIZONTAL);

  return 1;
}

static char* eflProgressBarGetOrientationAttrib(Ihandle* ih)
{
  Eo* pbar = iupeflGetWidget(ih);
  Efl_Ui_Layout_Orientation orient;

  if (!pbar)
    return "HORIZONTAL";

  orient = efl_ui_layout_orientation_get(pbar);
  return ((orient & EFL_UI_LAYOUT_ORIENTATION_AXIS_BITMASK) == EFL_UI_LAYOUT_ORIENTATION_VERTICAL) ? "VERTICAL" : "HORIZONTAL";
}

static int eflProgressBarMapMethod(Ihandle* ih)
{
  Eo* parent;
  Eo* pbar;

  parent = iupeflGetParentWidget(ih);
  if (!parent)
    return IUP_ERROR;

  iupAttribSet(ih, "_IUPEFL_CIRCULAR", NULL);

  if (iupAttribGetBoolean(ih, "CIRCULAR"))
  {
    pbar = efl_add(EFL_UI_PROGRESSBAR_CLASS, parent,
                   efl_ui_widget_style_set(efl_added, "wheel"));
    if (!pbar)
      return IUP_ERROR;

    ih->handle = (InativeHandle*)pbar;
    iupAttribSet(ih, "_IUPEFL_CIRCULAR", "1");
    ih->data->marquee = 1;
    efl_ui_progressbar_show_progress_label_set(pbar, EINA_FALSE);
    iupeflBaseAddCallbacks(ih, pbar);
    efl_event_callback_add(pbar, EFL_GFX_ENTITY_EVENT_VISIBILITY_CHANGED, eflProgressBarVisibilityChanged, ih);
    iupeflAddToParent(ih);
    eflProgressBarUpdateInfinite(ih, pbar);
    return IUP_NOERROR;
  }

  pbar = efl_add(EFL_UI_PROGRESSBAR_CLASS, parent);
  if (!pbar)
    return IUP_ERROR;

  ih->handle = (InativeHandle*)pbar;

  if (iupStrEqualNoCase(iupAttribGet(ih, "ORIENTATION"), "VERTICAL"))
  {
    efl_ui_layout_orientation_set(pbar, EFL_UI_LAYOUT_ORIENTATION_VERTICAL | EFL_UI_LAYOUT_ORIENTATION_INVERTED);

    if (ih->userheight < ih->userwidth)
    {
      int tmp = ih->userheight;
      ih->userheight = ih->userwidth;
      ih->userwidth = tmp;
    }
  }
  else
    efl_ui_layout_orientation_set(pbar, EFL_UI_LAYOUT_ORIENTATION_HORIZONTAL);

  efl_ui_range_limits_set(pbar, ih->data->vmin, ih->data->vmax);

  efl_ui_progressbar_show_progress_label_set(pbar, EINA_FALSE);

  if (!ih->data->marquee)
    efl_ui_range_value_set(pbar, ih->data->value);

  iupeflBaseAddCallbacks(ih, pbar);
  efl_event_callback_add(pbar, EFL_GFX_ENTITY_EVENT_VISIBILITY_CHANGED, eflProgressBarVisibilityChanged, ih);

  iupeflAddToParent(ih);
  eflProgressBarUpdateInfinite(ih, pbar);

  return IUP_NOERROR;
}

IUP_SDK_API void iupdrvProgressBarGetMinSize(Ihandle* ih, int* w, int* h)
{
  if (iupStrEqualNoCase(iupAttribGet(ih, "ORIENTATION"), "VERTICAL"))
  {
    *w = 20;
    *h = 100;
  }
  else
  {
    *w = 100;
    *h = 20;
  }
}

IUP_SDK_API void iupdrvProgressBarInitClass(Iclass* ic)
{
  ic->Map = eflProgressBarMapMethod;

  iupClassRegisterAttribute(ic, "VALUE", iProgressBarGetValueAttrib, eflProgressBarSetValueAttrib, NULL, NULL, IUPAF_NO_DEFAULTVALUE | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "MIN", NULL, eflProgressBarSetMinAttrib, IUPAF_SAMEASSYSTEM, "0", IUPAF_NOT_MAPPED);
  iupClassRegisterAttribute(ic, "MAX", NULL, eflProgressBarSetMaxAttrib, IUPAF_SAMEASSYSTEM, "1", IUPAF_NOT_MAPPED);
  iupClassRegisterAttribute(ic, "MARQUEE", eflProgressBarGetMarqueeAttrib, eflProgressBarSetMarqueeAttrib, NULL, NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "DASHED", NULL, NULL, NULL, NULL, IUPAF_NOT_SUPPORTED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "ORIENTATION", eflProgressBarGetOrientationAttrib, eflProgressBarSetOrientationAttrib, IUPAF_SAMEASSYSTEM, "HORIZONTAL", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "BGCOLOR", NULL, iupeflSetBgColorAttrib, IUPAF_SAMEASSYSTEM, "DLGBGCOLOR", IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "FGCOLOR", NULL, NULL, NULL, NULL, IUPAF_NOT_SUPPORTED|IUPAF_DEFAULT);
}
