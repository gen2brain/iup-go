/** \file
 * \brief IupPopover control
 *
 * See Copyright Notice in "iup.h"
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "iup.h"

#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_stdcontrols.h"
#include "iup_class.h"
#include "iup_drvinfo.h"

#include "iup_popover.h"
#include "iup_childtree.h"


/*****************************************************************************\
|* Shared Helpers                                                            *|
\*****************************************************************************/

IUP_API int iupPopoverGetPosition(Ihandle* ih)
{
  char* pos = iupAttribGetStr(ih, "PLACEMENT");

  if (iupStrEqualNoCase(pos, "TOP"))          return IUP_POPOVER_TOP;
  if (iupStrEqualNoCase(pos, "LEFT"))         return IUP_POPOVER_LEFT;
  if (iupStrEqualNoCase(pos, "RIGHT"))        return IUP_POPOVER_RIGHT;
  if (iupStrEqualNoCase(pos, "BOTTOMLEFT"))   return IUP_POPOVER_BOTTOMLEFT;
  if (iupStrEqualNoCase(pos, "BOTTOMRIGHT"))  return IUP_POPOVER_BOTTOMRIGHT;
  if (iupStrEqualNoCase(pos, "TOPLEFT"))      return IUP_POPOVER_TOPLEFT;
  if (iupStrEqualNoCase(pos, "TOPRIGHT"))     return IUP_POPOVER_TOPRIGHT;
  if (iupStrEqualNoCase(pos, "LEFTBOTTOM"))   return IUP_POPOVER_LEFTBOTTOM;
  if (iupStrEqualNoCase(pos, "LEFTTOP"))      return IUP_POPOVER_LEFTTOP;
  if (iupStrEqualNoCase(pos, "RIGHTBOTTOM"))  return IUP_POPOVER_RIGHTBOTTOM;
  if (iupStrEqualNoCase(pos, "RIGHTTOP"))     return IUP_POPOVER_RIGHTTOP;

  return IUP_POPOVER_BOTTOM;
}

static void iPopoverCalcXY(int position,
  int ax, int ay, int aw, int ah,
  int pw, int ph,
  int* x, int* y)
{
  switch (position)
  {
  case IUP_POPOVER_TOP:
    *x = ax + (aw - pw) / 2;
    *y = ay - ph;
    break;
  case IUP_POPOVER_LEFT:
    *x = ax - pw;
    *y = ay + (ah - ph) / 2;
    break;
  case IUP_POPOVER_RIGHT:
    *x = ax + aw;
    *y = ay + (ah - ph) / 2;
    break;
  case IUP_POPOVER_BOTTOMLEFT:
    *x = ax;
    *y = ay + ah;
    break;
  case IUP_POPOVER_BOTTOMRIGHT:
    *x = ax + aw - pw;
    *y = ay + ah;
    break;
  case IUP_POPOVER_TOPLEFT:
    *x = ax;
    *y = ay - ph;
    break;
  case IUP_POPOVER_TOPRIGHT:
    *x = ax + aw - pw;
    *y = ay - ph;
    break;
  case IUP_POPOVER_LEFTBOTTOM:
    *x = ax - pw;
    *y = ay + ah - ph;
    break;
  case IUP_POPOVER_LEFTTOP:
    *x = ax - pw;
    *y = ay;
    break;
  case IUP_POPOVER_RIGHTBOTTOM:
    *x = ax + aw;
    *y = ay + ah - ph;
    break;
  case IUP_POPOVER_RIGHTTOP:
    *x = ax + aw;
    *y = ay;
    break;
  case IUP_POPOVER_BOTTOM:
  default:
    *x = ax + (aw - pw) / 2;
    *y = ay + ah;
    break;
  }
}

static int iPopoverFlipPosition(int position)
{
  switch (position)
  {
  case IUP_POPOVER_BOTTOM:      return IUP_POPOVER_TOP;
  case IUP_POPOVER_TOP:         return IUP_POPOVER_BOTTOM;
  case IUP_POPOVER_LEFT:        return IUP_POPOVER_RIGHT;
  case IUP_POPOVER_RIGHT:       return IUP_POPOVER_LEFT;
  case IUP_POPOVER_BOTTOMLEFT:  return IUP_POPOVER_TOPLEFT;
  case IUP_POPOVER_BOTTOMRIGHT: return IUP_POPOVER_TOPRIGHT;
  case IUP_POPOVER_TOPLEFT:     return IUP_POPOVER_BOTTOMLEFT;
  case IUP_POPOVER_TOPRIGHT:    return IUP_POPOVER_BOTTOMRIGHT;
  case IUP_POPOVER_LEFTBOTTOM:  return IUP_POPOVER_RIGHTBOTTOM;
  case IUP_POPOVER_LEFTTOP:     return IUP_POPOVER_RIGHTTOP;
  case IUP_POPOVER_RIGHTBOTTOM: return IUP_POPOVER_LEFTBOTTOM;
  case IUP_POPOVER_RIGHTTOP:    return IUP_POPOVER_LEFTTOP;
  default:                      return IUP_POPOVER_TOP;
  }
}

static int iPopoverCalcOverflow(int x, int y, int pw, int ph, int bx, int by, int bw, int bh)
{
  int overflow = 0;
  if (x < bx) overflow += bx - x;
  if (y < by) overflow += by - y;
  if (x + pw > bx + bw) overflow += (x + pw) - (bx + bw);
  if (y + ph > by + bh) overflow += (y + ph) - (by + bh);
  return overflow;
}

static void iPopoverGetMonitorBounds(int px, int py, int* bx, int* by, int* bw, int* bh)
{
  char* info = IupGetGlobal("MONITORSINFO");
  int sw, sh;

  iupdrvGetScreenSize(&sw, &sh);

  *bx = 0;
  *by = 0;
  *bw = sw;
  *bh = sh;

  while (info)
  {
    int x, y, w, h;
    if (!iupStrToRect(info, &x, &y, &w, &h))
      break;
    if (px >= x && px < x + w && py >= y && py < y + h)
    {
      *bx = x;
      *by = y;
      *bw = w;
      *bh = h;
      break;
    }
    info = strchr(info, '\n');
    if (info)
      info++;
  }

  if (*bx == 0 && *by == 0)
  {
    if (*bw > sw) *bw = sw;
    if (*bh > sh) *bh = sh;
  }
}

IUP_API void iupPopoverCalcPosition(Ihandle* ih,
  int ax, int ay, int aw, int ah,
  int pw, int ph,
  int* x, int* y)
{
  int position = iupPopoverGetPosition(ih);
  int bx, by, bw, bh;

  iPopoverGetMonitorBounds(ax + aw / 2, ay + ah / 2, &bx, &by, &bw, &bh);

  iPopoverCalcXY(position, ax, ay, aw, ah, pw, ph, x, y);

  if (iupAttribGetBoolean(ih, "AUTOFLIP"))
  {
    int overflow = iPopoverCalcOverflow(*x, *y, pw, ph, bx, by, bw, bh);
    if (overflow > 0)
    {
      int flipped = iPopoverFlipPosition(position);
      int fx, fy;

      iPopoverCalcXY(flipped, ax, ay, aw, ah, pw, ph, &fx, &fy);

      if (iPopoverCalcOverflow(fx, fy, pw, ph, bx, by, bw, bh) < overflow)
      {
        *x = fx;
        *y = fy;
      }
    }
  }

  *x += iupAttribGetInt(ih, "OFFSETX");
  *y += iupAttribGetInt(ih, "OFFSETY");

  if (*x + pw > bx + bw) *x = bx + bw - pw;
  if (*y + ph > by + bh) *y = by + bh - ph;
  if (*x < bx) *x = bx;
  if (*y < by) *y = by;
}

/*****************************************************************************\
|* Methods                                                                   *|
\*****************************************************************************/

static void iPopoverApplyAnchorRect(Ihandle* ih, int* x, int* y, int* w, int* h)
{
  int x1, y1, x2, y2;
  if (!iupStrToRect(iupAttribGet(ih, "ANCHORRECT"), &x1, &y1, &x2, &y2))
    return;

  *x += x1;
  *y += y1;
  *w = x2 > x1 ? x2 - x1 : 0;
  *h = y2 > y1 ? y2 - y1 : 0;
}

IUP_SDK_API InativeHandle* iupPopoverGetAnchorHandle(Ihandle* ih, int* x, int* y, int* w, int* h)
{
  Ihandle* anchor = (Ihandle*)iupAttribGet(ih, "_IUP_POPOVER_ANCHOR");
  InativeHandle* handle;
  if (!anchor || !anchor->handle)
    return NULL;

  *w = anchor->currentwidth;
  *h = anchor->currentheight;

  if (anchor->iclass->nativetype != IUP_TYPEVOID)
  {
    *x = 0;
    *y = 0;
    handle = anchor->handle;
  }
  else
  {
    *x = anchor->x;
    *y = anchor->y;
    handle = iupChildTreeGetNativeParentHandle(anchor);
  }

  iPopoverApplyAnchorRect(ih, x, y, w, h);
  return handle;
}

static int iPopoverSetAnchorAttrib(Ihandle* ih, const char* value)
{
  /* Can only be set before map */
  if (ih->handle)
    return 0;

  /* value is the handle name set by IupSetAttributeHandle */
  if (value)
  {
    Ihandle* anchor = IupGetHandle(value);
    if (anchor)
      iupAttribSet(ih, "_IUP_POPOVER_ANCHOR", (char*)anchor);
  }

  return 1;
}

static char* iPopoverGetExpandAttrib(Ihandle* ih)
{
  /* Popover does not expand, it uses its child's natural size */
  (void)ih;
  return "NO";
}

static int iPopoverSetExpandAttrib(Ihandle* ih, const char* value)
{
  (void)ih;
  (void)value;
  return 0;
}

static void iPopoverComputeNaturalSizeMethod(Ihandle* ih, int* w, int* h, int* children_expand)
{
  if (ih->firstchild)
  {
    iupBaseComputeNaturalSize(ih->firstchild);

    *w = ih->firstchild->naturalwidth;
    *h = ih->firstchild->naturalheight;
    *children_expand = ih->firstchild->expand;
  }
  else
  {
    *w = 0;
    *h = 0;
    *children_expand = 0;
  }
}

static void iPopoverSetChildrenCurrentSizeMethod(Ihandle* ih, int shrink)
{
  if (ih->firstchild)
  {
    iupBaseSetCurrentSize(ih->firstchild, ih->currentwidth, ih->currentheight, shrink);
  }
}

static void iPopoverSetChildrenPositionMethod(Ihandle* ih, int x, int y)
{
  if (ih->firstchild)
    iupBaseSetPosition(ih->firstchild, x, y);
}

static int iPopoverCreateMethod(Ihandle* ih, void** params)
{
  if (params)
  {
    Ihandle** iparams = (Ihandle**)params;
    if (iparams[0])
      IupAppend(ih, iparams[0]);
  }

  return IUP_NOERROR;
}

/*****************************************************************************\
|* Class Registration                                                        *|
\*****************************************************************************/

Iclass* iupPopoverNewClass(void)
{
  Iclass* ic = iupClassNew(NULL);

  ic->name = "popover";
  ic->cons = "Popover";
  ic->format = "h";
  ic->nativetype = IUP_TYPECONTROL;
  ic->childtype = IUP_CHILDMANY+1;
  ic->is_interactive = 0;

  /* Class functions */
  ic->New = iupPopoverNewClass;
  ic->Create = iPopoverCreateMethod;

  ic->ComputeNaturalSize = iPopoverComputeNaturalSizeMethod;
  ic->SetChildrenCurrentSize = iPopoverSetChildrenCurrentSizeMethod;
  ic->SetChildrenPosition = iPopoverSetChildrenPositionMethod;

  /* Callbacks */
  iupClassRegisterCallback(ic, "SHOW_CB", "i");

  /* Common, must be before driver so driver can override VISIBLE */
  iupBaseRegisterCommonAttrib(ic);

  /* Driver initializes Map/UnMap and attributes (including VISIBLE override) */
  iupdrvPopoverInitClass(ic);

  iupClassRegisterAttribute(ic, "EXPAND", iPopoverGetExpandAttrib, iPopoverSetExpandAttrib, NULL, NULL, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);

  /* Popover specific attributes */
  iupClassRegisterAttribute(ic, "ANCHOR", NULL, iPopoverSetAnchorAttrib, NULL, NULL, IUPAF_IHANDLENAME | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "PLACEMENT", NULL, NULL, IUPAF_SAMEASSYSTEM, "BOTTOM", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "ARROW", NULL, NULL, IUPAF_SAMEASSYSTEM, "YES", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "AUTOHIDE", NULL, NULL, IUPAF_SAMEASSYSTEM, "YES", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "OFFSETX", NULL, NULL, IUPAF_SAMEASSYSTEM, "0", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "OFFSETY", NULL, NULL, IUPAF_SAMEASSYSTEM, "0", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "AUTOFLIP", NULL, NULL, IUPAF_SAMEASSYSTEM, "YES", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "ANCHORRECT", NULL, NULL, NULL, NULL, IUPAF_NO_INHERIT);

  return ic;
}

IUP_API Ihandle* IupPopover(Ihandle* child)
{
  void* children[2];
  children[0] = (void*)child;
  children[1] = NULL;
  return IupCreatev("popover", children);
}
