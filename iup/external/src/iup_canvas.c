/** \file
 * \brief Canvas Control.
 *
 * See Copyright Notice in "iup.h"
 */

#include <stdio.h>
#include <stdlib.h>

#include "iup.h"
#include "iupcbs.h"
#include "iupdraw.h"

#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_drv.h"
#include "iup_drvfont.h"
#include "iup_stdcontrols.h"
#include "iup_drvdraw.h"
#include "iup_draw.h"
#include "iup_canvas.h"


void iupCanvasCalcScrollIntPos(double min, double max, double page, double pos, int imin, int imax, int* ipage,  int* ipos)
{
  double range = max-min;
  int irange = imax-imin;
  double ratio = ((double)irange)/range;

  *ipage = (int)(page*ratio);
  if (*ipage > irange) *ipage = irange;
  if (*ipage < 1) *ipage = 1;

  if (ipos)
  {
    *ipos = (int)((pos-min)*ratio) + imin;
    if (*ipos < imin) *ipos = imin;
    if (*ipos > (imax - *ipage)) *ipos = imax - *ipage;
  }
}

void iupCanvasCalcScrollRealPos(double min, double max, double* pos, int imin, int imax, int ipage, int* ipos)
{
  double range = max-min;
  int irange = imax-imin;
  double ratio = ((double)irange)/range;

  if (*ipos < imin) *ipos = imin;
  if (*ipos > (imax - ipage)) *ipos = imax - ipage;

  *pos = min + ((double)(*ipos-imin))/ratio;
}

char* iupCanvasGetPosXAttrib(Ihandle* ih)
{
  return iupStrReturnDouble(ih->data->posx);
}

char* iupCanvasGetPosYAttrib(Ihandle* ih)
{
  return iupStrReturnDouble(ih->data->posy);
}

static char* iCanvasGetScrollbarAttrib(Ihandle* ih)
{
  if (!ih->handle)
    return NULL; /* get from the hash table */

  if (ih->data->sb & IUP_SB_HORIZ && ih->data->sb & IUP_SB_VERT)
    return "YES";
  else if (ih->data->sb & IUP_SB_HORIZ)
    return "HORIZONTAL";
  else if (ih->data->sb & IUP_SB_VERT)
    return "VERTICAL";
  else
    return "NO";
}

static int iCanvasSetUpdateRectAttrib(Ihandle* ih, const char* value)
{
  (void)value;
  if (ih->handle)
    iupdrvPostRedraw(ih);
  return 0;
}

static int iCanvasCreateMethod(Ihandle* ih, void** params)
{
  (void)params;

  ih->data = iupALLOCCTRLDATA();

  /* default EXPAND is YES */
  ih->expand = IUP_EXPAND_BOTH;

  return IUP_NOERROR;
}

static void iCanvasComputeNaturalSizeMethod(Ihandle* ih, int* w, int* h, int* children_expand)
{
  int natural_w = 0, natural_h = 0;
  (void)children_expand; /* unset if not a container */

  /* canvas natural size is 1 character */
  iupdrvFontGetCharSize(ih, &natural_w, &natural_h);

  *w = natural_w;
  *h = natural_h;
}

/******************************************************************************/

static char* iCanvasGetDrawImageAttrib(Ihandle* ih)
{
  Ihandle* prev_image = (Ihandle*)iupAttribGet(ih, "_IUP_DRAWIMAGE_CACHE");
  Ihandle* image;
  char* name;

  if (prev_image)
  {
    name = iupAttribGet(ih, "_IUP_DRAWIMAGE_NAME");
    if (name)
      IupSetHandle(name, NULL);
    IupDestroy(prev_image);
    iupAttribSet(ih, "_IUP_DRAWIMAGE_CACHE", NULL);
  }

  image = IupDrawGetImage(ih);
  if (!image)
    return NULL;

  iupAttribSetStrf(ih, "_IUP_DRAWIMAGE_NAME", "_IUP_DRAWIMAGE_%p", (void*)ih);
  name = iupAttribGet(ih, "_IUP_DRAWIMAGE_NAME");
  IupSetHandle(name, image);
  iupAttribSet(ih, "_IUP_DRAWIMAGE_CACHE", (char*)image);

  return name;
}

IUP_API Ihandle* IupCanvas(void)
{
  return IupCreate("canvas");
}

IUP_SDK_API void iupCanvasKeyboardGrabChanged(Ihandle* ih, int granted)
{
  IFni cb;

  iupAttribSet(ih, "_IUPCANVAS_GRAB_ACTIVE", granted ? "1" : NULL);

  cb = (IFni)IupGetCallback(ih, "KEYBOARDGRAB_CB");
  if (cb && cb(ih, granted) == IUP_CLOSE)
    IupExitLoop();
}

IUP_SDK_API int iupCanvasKeyboardGrabActive(Ihandle* ih)
{
  return ih && iupObjectCheck(ih) && ih->iclass->nativetype == IUP_TYPECANVAS && iupAttribGet(ih, "_IUPCANVAS_GRAB_ACTIVE") != NULL;
}

IUP_SDK_API void iupCanvasPointerGrabChanged(Ihandle* ih, const char* mode)
{
  IFns cb;

  iupAttribSetStr(ih, "_IUPCANVAS_PGRAB_ACTIVE", mode);

  cb = (IFns)IupGetCallback(ih, "POINTERGRAB_CB");
  if (cb && cb(ih, (char*)(mode ? mode : "NO")) == IUP_CLOSE)
    IupExitLoop();
}

static int iCanvasSetPointerGrabAttrib(Ihandle* ih, const char* value)
{
  const char* mode = NULL;
  const char* prev = iupAttribGet(ih, "_IUPCANVAS_PGRAB_REQUEST");

  if (iupStrEqualNoCase(value, "CONFINE"))
    mode = "CONFINE";
  else if (iupStrEqualNoCase(value, "LOCK"))
    mode = "LOCK";

  iupAttribSet(ih, "_IUPCANVAS_PGRAB_REQUEST", mode);

  if (ih->handle && ih == IupGetFocus() && !(mode && iupStrEqual(iupAttribGet(ih, "_IUPCANVAS_PGRAB_ACTIVE"), mode)))
  {
    if (prev || iupAttribGet(ih, "_IUPCANVAS_PGRAB_ACTIVE"))
      iupdrvCanvasPointerGrab(ih, NULL);
    if (mode)
      iupdrvCanvasPointerGrab(ih, mode);
  }

  return 0;
}

static char* iCanvasGetPointerGrabAttrib(Ihandle* ih)
{
  const char* active = iupAttribGet(ih, "_IUPCANVAS_PGRAB_ACTIVE");
  return iupStrReturnStr(active ? active : "NO");
}

static int iCanvasSetKeyboardGrabAttrib(Ihandle* ih, const char* value)
{
  int grab = iupStrBoolean(value);
  int prev = iupAttribGet(ih, "_IUPCANVAS_GRAB_REQUEST") != NULL;

  iupAttribSet(ih, "_IUPCANVAS_GRAB_REQUEST", grab ? "1" : NULL);

  if (ih->handle && ih == IupGetFocus() && !(grab && iupAttribGet(ih, "_IUPCANVAS_GRAB_ACTIVE")))
  {
    if (prev || iupAttribGet(ih, "_IUPCANVAS_GRAB_ACTIVE"))
      iupdrvCanvasKeyboardGrab(ih, 0);
    if (grab)
      iupdrvCanvasKeyboardGrab(ih, 1);
  }

  return 0;
}

static char* iCanvasGetKeyboardGrabAttrib(Ihandle* ih)
{
  return iupStrReturnBoolean(iupAttribGet(ih, "_IUPCANVAS_GRAB_ACTIVE") != NULL);
}

Iclass* iupCanvasNewClass(void)
{
  Iclass* ic = iupClassNew(NULL);

  ic->name = "canvas";
  ic->format = NULL; /* no parameters */
  ic->nativetype = IUP_TYPECANVAS;
  ic->childtype = IUP_CHILDNONE;
  ic->is_interactive = 1;

  /* Class functions */
  ic->New = iupCanvasNewClass;
  ic->Create = iCanvasCreateMethod;
  ic->ComputeNaturalSize = iCanvasComputeNaturalSizeMethod;

  ic->LayoutUpdate = iupdrvBaseLayoutUpdateMethod;
  ic->UnMap = iupdrvBaseUnMapMethod;

  /* Callbacks */
  iupClassRegisterCallback(ic, "RESIZE_CB", "ii");
  iupClassRegisterCallback(ic, "FOCUS_CB", "i");
  iupClassRegisterCallback(ic, "WOM_CB", "i");
  iupClassRegisterCallback(ic, "BUTTON_CB", "iiiis");
  iupClassRegisterCallback(ic, "MOTION_CB", "iis");
  iupClassRegisterCallback(ic, "KEYPRESS_CB", "ii");
  iupClassRegisterCallback(ic, "TEXTINPUT_CB", "s");
  iupClassRegisterCallback(ic, "ACTION", "");
  iupClassRegisterCallback(ic, "SCROLL_CB", "iff");
  iupClassRegisterCallback(ic, "WHEEL_CB", "fiis");
  iupClassRegisterCallback(ic, "HWHEEL_CB", "fiis");
  iupClassRegisterCallback(ic, "KEYBOARDGRAB_CB", "i");
  iupClassRegisterCallback(ic, "POINTERGRAB_CB", "s");
  iupClassRegisterCallback(ic, "RELMOTION_CB", "dds");

  /* Common Callbacks */
  iupBaseRegisterCommonCallbacks(ic);

  /* Common */
  iupBaseRegisterCommonAttrib(ic);

  /* Change the default to YES */
  iupClassRegisterReplaceAttribDef(ic, "EXPAND", IUPAF_SAMEASSYSTEM, "YES");

  /* Visual */
  iupBaseRegisterVisualAttrib(ic);

  /* Drag&Drop */
  iupdrvRegisterDragDropAttrib(ic);

  /* IupCanvas only */
  iupClassRegisterAttribute(ic, "CURSOR", NULL, iupdrvBaseSetCursorAttrib, IUPAF_SAMEASSYSTEM, "ARROW", IUPAF_IHANDLENAME|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "XMIN", NULL, NULL, IUPAF_SAMEASSYSTEM, "0", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "XMAX", NULL, NULL, IUPAF_SAMEASSYSTEM, "1", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "YMIN", NULL, NULL, IUPAF_SAMEASSYSTEM, "0", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "YMAX", NULL, NULL, IUPAF_SAMEASSYSTEM, "1", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "LINEX", NULL, NULL, NULL, NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "LINEY", NULL, NULL, NULL, NULL, IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "SCROLLBAR", iCanvasGetScrollbarAttrib, NULL, NULL, NULL, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "YAUTOHIDE", NULL, NULL, IUPAF_SAMEASSYSTEM, "YES", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "XAUTOHIDE", NULL, NULL, IUPAF_SAMEASSYSTEM, "YES", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "XHIDDEN", NULL, NULL, NULL, NULL, IUPAF_READONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "YHIDDEN", NULL, NULL, NULL, NULL, IUPAF_READONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SB_RESIZE", NULL, NULL, NULL, NULL, IUPAF_READONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "WHEELDROPFOCUS", NULL, NULL, NULL, NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "KEYBOARDGRAB", iCanvasGetKeyboardGrabAttrib, iCanvasSetKeyboardGrabAttrib, NULL, NULL, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "POINTERGRAB", iCanvasGetPointerGrabAttrib, iCanvasSetPointerGrabAttrib, NULL, NULL, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "UPDATERECT", NULL, iCanvasSetUpdateRectAttrib, NULL, NULL, IUPAF_WRITEONLY | IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "BORDER", NULL, NULL, IUPAF_SAMEASSYSTEM, "YES", IUPAF_DEFAULT);

  iupDrawRegisterAttributes(ic);
  iupClassRegisterAttribute(ic, "DRAWIMAGE", iCanvasGetDrawImageAttrib, NULL, NULL, NULL, IUPAF_READONLY | IUPAF_NO_INHERIT | IUPAF_IHANDLENAME);

  iupdrvCanvasInitClass(ic);

  return ic;
}
